// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/System.h"

#include "core/Paths.h"

#include <QFile>
#include <QProcess>
#include <QThread>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <grp.h>
#include <linux/loop.h>
#include <new>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lifus {

namespace {

QString reason()
{
	return QString::fromLocal8Bit(strerror(errno));
}

// The user behind pkexec or sudo. Root itself if there is none.
uid_t callingUser()
{
	for (const auto name : {"PKEXEC_UID", "SUDO_UID"}) {
		auto valid = false;
		const auto id = qEnvironmentVariableIntValue(name, &valid);
		if (valid && id > 0)
			return uid_t(id);
	}
	return getuid();
}

// Takes the identity of the user for as long as it exists.
class AsUser
{
public:
	AsUser()
	{
		const auto id = callingUser();
		if (id == 0 || geteuid() != 0)
			return;
		const auto user = getpwuid(id);
		if (!user)
			throw makeError("internal", QStringLiteral("Unknown user %1").arg(id));
		mGroups.resize(getgroups(0, nullptr));
		if (getgroups(int(mGroups.size()), mGroups.data()) < 0)
			throw makeError("internal", QStringLiteral("Cannot read the groups"));
		mActive = true;
		if (initgroups(user->pw_name, user->pw_gid) != 0 || setegid(user->pw_gid) != 0 || seteuid(id) != 0) {
			restore();
			throw makeError("internal", QStringLiteral("Cannot switch to user %1").arg(id));
		}
	}
	~AsUser() { restore(); }

private:
	void restore()
	{
		if (!mActive)
			return;
		mActive = false;
		if (seteuid(0) != 0 || setegid(0) != 0 || setgroups(size_t(mGroups.size()), mGroups.data()) != 0)
			_exit(70);
	}

	bool mActive = false;
	QVector<gid_t> mGroups;
};

} // namespace

void Descriptor::reset(int value)
{
	if (mValue >= 0)
		close(mValue);
	mValue = value;
}

AlignedBuffer makeBuffer(size_t size)
{
	void *data = nullptr;
	if (posix_memalign(&data, 4096, size) != 0)
		throw std::bad_alloc();
	return AlignedBuffer(static_cast<char *>(data));
}

void dropCache(int file, qint64 offset, qint64 size)
{
	posix_fadvise(file, off_t(offset), off_t(size), POSIX_FADV_DONTNEED);
}

bool writeOut(int file, qint64 offset, qint64 size)
{
	// Some file systems cannot do it. They still tell about errors when the whole file is written.
	const auto written = sync_file_range(file, off64_t(offset), off64_t(size),
		SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER) == 0
		|| errno == EINVAL || errno == ENOSYS || errno == ESPIPE || errno == EOPNOTSUPP;
	const auto number = errno;
	dropCache(file, 0, offset + size);
	errno = number;
	return written;
}

ssize_t withRetries(Reporter &reporter, const QString &operation, const std::function<ssize_t()> &transfer)
{
	const auto MostRetries = 5;
	const auto Pause = 100;
	for (auto attempt = 1;; ++attempt) {
		const auto count = transfer();
		if (count >= 0)
			return count;
		const auto number = errno;
		if (number == EINTR) {
			--attempt;
			continue;
		}
		if ((number != EIO && number != EBUSY) || attempt > MostRetries) {
			errno = number;
			return count;
		}
		reporter.log(QStringLiteral("%1: %2, trying again (%3 of %4)").arg(operation, QString::fromLocal8Bit(strerror(number)))
			.arg(attempt).arg(MostRetries));
		for (auto waited = 0; waited < Pause * attempt; waited += Pause) {
			reporter.checkCancelled();
			QThread::msleep(Pause);
		}
	}
}

int UserFiles::open(const QString &path, int flags, mode_t mode, dev_t &device)
{
	const AsUser user;
	const auto file = ::open(QFile::encodeName(path).constData(), flags | O_CLOEXEC, mode);
	const auto number = errno;
	struct stat info;
	if (file >= 0 && fstat(file, &info) == 0) {
		if (!S_ISREG(info.st_mode)) {
			close(file);
			errno = EINVAL;
			return -1;
		}
		device = info.st_dev;
	}
	errno = number;
	return file;
}

int UserFiles::open(const QString &path, int flags, mode_t mode)
{
	dev_t device;
	return open(path, flags, mode, device);
}

void UserFiles::remove(const QString &path)
{
	const AsUser user;
	unlink(QFile::encodeName(path).constData());
}

QPair<uid_t, gid_t> UserFiles::owner()
{
	const auto user = getpwuid(callingUser());
	return user ? qMakePair(user->pw_uid, user->pw_gid) : qMakePair(uid_t(0), gid_t(0));
}

QByteArray Tool::run(const QString &name, const QStringList &arguments, const QByteArray &input)
{
	const auto program = findTool(name);
	if (program.isEmpty())
		throw makeError("tool-missing", name, {{"tool", name}});
	mReporter.log(QStringLiteral("Run: %1 %2").arg(name, arguments.join(QLatin1Char(' '))));

	QProcess process;
	QProcessEnvironment environment;
	environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
	environment.insert(QStringLiteral("PATH"), QStringLiteral("/usr/sbin:/usr/bin:/sbin:/bin"));
	process.setProcessEnvironment(environment);
	process.setProcessChannelMode(QProcess::MergedChannels);
	process.setWorkingDirectory(QStringLiteral("/"));
	process.start(program, arguments);
	if (!process.waitForStarted())
		throw makeError("tool", name + QStringLiteral(": ") + process.errorString(), {{"tool", name}});
	process.write(input);
	process.closeWriteChannel();
	while (!process.waitForFinished(100) && process.state() != QProcess::NotRunning) {
		if (mReporter.isCancelled()) {
			process.terminate();
			if (!process.waitForFinished(5000))
				process.kill();
			process.waitForFinished(5000);
			mReporter.checkCancelled();
		}
	}
	const auto output = process.readAll();
	if (!output.trimmed().isEmpty())
		mReporter.log(QString::fromUtf8(output).trimmed());
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		throw makeError("tool", QStringLiteral("%1 ended with code %2").arg(name).arg(process.exitCode()), {{"tool", name}});
	}
	return output;
}

WorkFolder::WorkFolder()
{
	mPath = "/run/lifus-XXXXXX";
	if (!mkdtemp(mPath.data()))
		throw makeError("internal", QStringLiteral("Cannot create a folder in /run: ") + reason());
}

WorkFolder::~WorkFolder()
{
	// Only empty folders are removed, so nothing is lost if something is still mounted.
	for (const auto &folder : qAsConst(mFolders))
		rmdir(folder.constData());
	rmdir(mPath.constData());
}

QString WorkFolder::create(const QString &name)
{
	const auto path = mPath + '/' + name.toLocal8Bit();
	if (mkdir(path.constData(), 0700) == 0)
		mFolders.append(path);
	else if (errno != EEXIST)
		throw makeError("internal", QStringLiteral("Cannot create a folder in /run: ") + reason());
	return QString::fromLocal8Bit(path);
}

Mount::Mount(const QString &source, const QString &folder, const QByteArray &type, unsigned long flags, const QByteArray &options)
{
	const auto path = folder.toLocal8Bit();
	if (mount(source.toLocal8Bit().constData(), path.constData(), type.constData(), flags | MS_NODEV | MS_NOSUID | MS_NOEXEC,
			options.constData()) != 0) {
		throw makeError("mount", QStringLiteral("Cannot mount %1 as %2: %3").arg(source, QString::fromLatin1(type), reason()));
	}
	mPath = path;
}

Mount::Mount(Mount &&other) noexcept
{
	mPath.swap(other.mPath);
}

Mount &Mount::operator=(Mount &&other) noexcept
{
	mPath.swap(other.mPath);
	return *this;
}

Mount::~Mount()
{
	if (!mPath.isEmpty() && umount2(mPath.constData(), 0) != 0)
		umount2(mPath.constData(), MNT_DETACH);
}

void Mount::unmount()
{
	if (mPath.isEmpty())
		return;
	Descriptor folder(::open(mPath.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
	const auto synced = !folder.isValid() || syncfs(folder.get()) == 0;
	const auto error = driveError(QStringLiteral("Write the last data"));
	folder.reset();
	for (auto attempt = 0; umount2(mPath.constData(), 0) != 0; ++attempt) {
		if (errno != EBUSY || attempt == 50)
			throw driveError(QStringLiteral("Unmount"));
		QThread::msleep(100);
	}
	mPath.clear();
	if (!synced)
		throw error;
}

Mount Mount::ntfs(Reporter &reporter, const QString &source, const QString &folder, bool readOnly)
{
	if (!findTool(QStringLiteral("ntfs-3g")).isEmpty()) {
		auto options = QStringLiteral("big_writes,noatime,nodev,nosuid,noexec");
		if (readOnly)
			options += QStringLiteral(",ro");
		try {
			Tool(reporter).run(QStringLiteral("ntfs-3g"), {QStringLiteral("-o"), options, source, folder});
			Mount result;
			result.mPath = folder.toLocal8Bit();
			return result;
		} catch (const JobError &error) {
			if (error.code == QLatin1String("cancelled"))
				throw;
			reporter.log(QStringLiteral("ntfs-3g failed, trying the driver of the kernel"));
		}
	}
	return Mount(source, folder, "ntfs3", MS_NOATIME | (readOnly ? MS_RDONLY : 0), {});
}

LoopDevice::LoopDevice(int file)
{
	attach(file, LO_FLAGS_READ_ONLY, 0);
}

LoopDevice::LoopDevice(int file, quint32 sectorSize)
{
	attach(file, 0, sectorSize);
}

void LoopDevice::attach(int file, quint32 flags, quint32 sectorSize)
{
	const auto access = flags & LO_FLAGS_READ_ONLY ? O_RDONLY : O_RDWR;
	const Descriptor control(::open("/dev/loop-control", O_RDWR | O_CLOEXEC));
	if (!control.isValid())
		throw makeError("mount", QStringLiteral("Cannot open /dev/loop-control: ") + reason());
	for (auto attempt = 0; attempt < 20; ++attempt) {
		const auto number = ioctl(control.get(), LOOP_CTL_GET_FREE);
		if (number < 0)
			break;
		mPath = QStringLiteral("/dev/loop%1").arg(number);
		// Without udev the kernel may need a moment to create the node.
		for (auto wait = 0; wait < 20 && ::access(mPath.toLatin1().constData(), F_OK) != 0; ++wait)
			QThread::msleep(50);
		mDevice.reset(::open(mPath.toLatin1().constData(), access | O_CLOEXEC));
		loop_config config = {};
		config.fd = __u32(file);
		config.block_size = sectorSize;
		// Without this the data stays in memory twice, once for the device and once for the file.
		config.info.lo_flags = flags | LO_FLAGS_AUTOCLEAR | LO_FLAGS_DIRECT_IO;
		if (mDevice.isValid() && ioctl(mDevice.get(), LOOP_CONFIGURE, &config) == 0) {
			// The kernel quietly goes on without it if the file system of the file cannot do it.
			loop_info64 info = {};
			mIsDirect = ioctl(mDevice.get(), LOOP_GET_STATUS64, &info) == 0 && (info.lo_flags & LO_FLAGS_DIRECT_IO) != 0;
			return;
		}
		if (errno != EBUSY)
			break;
	}
	throw makeError("mount", QStringLiteral("Cannot create a loop device: ") + reason());
}

} // namespace lifus
