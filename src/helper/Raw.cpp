// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Raw.h"

#include "core/Format.h"
#include "core/ImageStream.h"

#include <QCryptographicHash>

#include <archive.h>
#include <archive_entry.h>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <functional>
#include <mutex>
#include <numeric>
#include <thread>
#include <unistd.h>

namespace lifus {

namespace {

const qint64 BlockSize = 4 * qint64(MiB);
const int BlockCount = 8;
// Written at once. Small enough to show progress and to stop soon on a drive with 1 MB per second.
const qint64 WriteSize = qint64(MiB);
// A saved drive is written to the disk of the PC in parts of this size.
const qint64 FlushSize = 64 * qint64(MiB);

struct Block
{
	AlignedBuffer data;
	qint64 size = 0;
};

// Reads ahead in a second thread, so that the slower side never waits for the faster one.
class ReadAhead
{
public:
	// The source fills a block and returns its size, 0 at the end. It may throw a JobError.
	explicit ReadAhead(std::function<qint64(char *)> source) :
		mSource(std::move(source))
	{
		for (auto i = 0; i < BlockCount; ++i)
			mFree.push_back({makeBuffer(size_t(BlockSize)), 0});
		mThread = std::thread([this] { run(); });
	}
	~ReadAhead()
	{
		{
			const std::lock_guard<std::mutex> lock(mMutex);
			mStop = true;
		}
		mChanged.notify_all();
		mThread.join();
	}
	// False at the end.
	bool take(Block &block)
	{
		std::unique_lock<std::mutex> lock(mMutex);
		mChanged.wait(lock, [this] { return !mFilled.empty() || mEnd; });
		if (mFilled.empty()) {
			if (mFailed)
				throw mError;
			return false;
		}
		block = std::move(mFilled.front());
		mFilled.pop_front();
		return true;
	}
	void giveBack(Block &&block)
	{
		{
			const std::lock_guard<std::mutex> lock(mMutex);
			mFree.push_back(std::move(block));
		}
		mChanged.notify_all();
	}

private:
	void run()
	{
		for (;;) {
			Block block;
			{
				std::unique_lock<std::mutex> lock(mMutex);
				mChanged.wait(lock, [this] { return !mFree.empty() || mStop; });
				if (mStop)
					return;
				block = std::move(mFree.front());
				mFree.pop_front();
			}
			auto failed = false;
			JobError error;
			try {
				block.size = mSource(block.data.get());
			} catch (const JobError &caught) {
				failed = true;
				error = caught;
			}
			const std::lock_guard<std::mutex> lock(mMutex);
			mFailed = failed;
			mError = error;
			mEnd = failed || block.size == 0;
			if (!mEnd)
				mFilled.push_back(std::move(block));
			mChanged.notify_all();
			if (mEnd)
				return;
		}
	}

	std::function<qint64(char *)> mSource;
	std::mutex mMutex;
	std::condition_variable mChanged;
	std::deque<Block> mFree;
	std::deque<Block> mFilled;
	bool mStop = false;
	bool mEnd = false;
	bool mFailed = false;
	JobError mError;
	std::thread mThread;
};

void writeFully(Reporter &reporter, int device, const char *data, qint64 size, quint64 offset)
{
	const auto operation = QStringLiteral("Write at %1").arg(offset);
	for (qint64 done = 0; done < size;) {
		const auto count = withRetries(reporter, operation, [&] { return pwrite(device, data + done, size_t(size - done), off_t(offset) + done); });
		if (count == 0)
			errno = ENOSPC;
		if (count <= 0)
			throw driveError(operation);
		done += count;
	}
}

// Writes a block in steps and tells the progress in between. The function gets the size of each step.
template<typename Function>
void writeInSteps(Reporter &reporter, int device, const Block &block, quint64 offset, const Function &written)
{
	for (qint64 done = 0; done < block.size; done += WriteSize) {
		reporter.checkCancelled();
		const auto size = qMin(WriteSize, block.size - done);
		writeFully(reporter, device, block.data.get() + done, size, offset + quint64(done));
		reporter.addBytes(quint64(size));
		written(size);
	}
}

// Returns less than the size only at the end of the drive.
qint64 readFully(Reporter &reporter, int device, char *data, qint64 size, quint64 offset)
{
	const auto operation = QStringLiteral("Read at %1").arg(offset);
	qint64 done = 0;
	while (done < size) {
		const auto count = withRetries(reporter, operation, [&] { return pread(device, data + done, size_t(size - done), off_t(offset) + done); });
		if (count < 0)
			throw driveError(operation);
		if (count == 0)
			break;
		done += count;
	}
	return done;
}

// Remembers what was written, block by block, to tell later where the drive differs.
class BlockCheck
{
public:
	void add(const char *data, qint64 size) { mExpected.append(hash(data, size)); }
	void compare(const char *data, qint64 size, quint64 offset)
	{
		if (mNext < mExpected.size() && hash(data, size) == mExpected[mNext++])
			return;
		if (mWrong++ == 0)
			mFirst = offset;
	}
	// Throws if a block differs or is missing.
	void finish() const
	{
		if (mWrong > 0)
			throw makeError("verify", QStringLiteral("%1 of %2 blocks of 4 MB differ, the first one is at %3").arg(mWrong).arg(mExpected.size()).arg(mFirst),
				{{"count", QString::number(mWrong)}, {"position", QString::number(mFirst)}});
		if (mNext != mExpected.size())
			throw makeError("verify", QStringLiteral("Only %1 of %2 blocks could be read").arg(mNext).arg(mExpected.size()));
	}

private:
	static QByteArray hash(const char *data, qint64 size)
	{
		QCryptographicHash result(QCryptographicHash::Blake2b_256);
		result.addData(data, size);
		return result.result();
	}
	QVector<QByteArray> mExpected;
	int mNext = 0;
	int mWrong = 0;
	quint64 mFirst = 0;
};

} // namespace

void writeRaw(Target &target, int image, bool skipUnused, bool verify, Reporter &reporter)
{
	const auto used = skipUnused && !ImageStream::isCompressed(image) ? usedExtents(image) : QVector<Extent>();
	target.wipe();
	// Direct writes need whole sectors.
	if (!used.isEmpty() && used.last().end() % target.sectorSize() == 0) {
		// The free space was cut out in whole megabytes, so the end of the last part may still be before the end of the image.
		if (used.last().end() > target.size())
			throw makeError("too-large", QStringLiteral("The image is larger than the drive"));
		reporter.log(QStringLiteral("Free space of the partitions is left out"));
		reporter.begin(QStringLiteral("write"));
		writeExtents(target, 0, image, used, verify, reporter);
		return;
	}
	quint64 written = 0;
	quint64 imageSize = 0;
	BlockCheck check;
	{
		const auto device = target.openExclusive(O_WRONLY | O_DIRECT);
		ImageStream stream(image);
		if (!stream.isOpen())
			throw makeError("image", stream.error());
		reporter.begin(QStringLiteral("write"));
		std::atomic<qint64> position {0};
		ReadAhead source([&](char *data) {
			const auto count = stream.read(data, BlockSize);
			if (count < 0)
				throw makeError("image", stream.error());
			position = stream.position();
			// The drive only accepts whole sectors.
			const auto sector = qint64(target.sectorSize());
			const auto padded = (count + sector - 1) / sector * sector;
			memset(data + count, 0, size_t(padded - count));
			imageSize += quint64(count);
			if (padded > 0)
				check.add(data, padded);
			return padded;
		});
		Block block;
		while (source.take(block)) {
			reporter.checkCancelled();
			if (written + quint64(block.size) > target.size())
				throw makeError("too-large", QStringLiteral("The image is larger than the drive"));
			// The blocks that were read ahead are still in memory, which hardly matters for the bar.
			writeInSteps(reporter, device.get(), block, written, [&](qint64 size) {
				written += quint64(size);
				reporter.progress(double(position) / double(qMax<qint64>(stream.fileSize(), 1)));
			});
			source.giveBack(std::move(block));
		}
		if (fsync(device.get()) != 0)
			throw driveError(QStringLiteral("Write the last data"));
	}
	reporter.log(QStringLiteral("Wrote %1 bytes").arg(imageSize));
	if (written == 0)
		throw makeError("image", QStringLiteral("The image is empty"));

	if (!verify)
		return;
	reporter.begin(QStringLiteral("verify"));
	const auto device = target.openExclusive(O_RDONLY | O_DIRECT);
	quint64 offset = 0;
	ReadAhead source([&](char *data) {
		const auto count = readFully(reporter, device.get(), data, qMin<qint64>(BlockSize, qint64(written - offset)), offset);
		if (count > 0)
			check.compare(data, count, offset);
		offset += quint64(count);
		return count;
	});
	Block block;
	quint64 checked = 0;
	while (source.take(block)) {
		reporter.checkCancelled();
		checked += quint64(block.size);
		reporter.addBytes(quint64(block.size));
		reporter.progress(double(checked) / double(written));
		source.giveBack(std::move(block));
	}
	check.finish();
	reporter.log(QStringLiteral("The drive is identical to the image"));
}

void writeExtents(Target &target, quint64 offset, int file, const QVector<Extent> &extents, bool verify, Reporter &reporter)
{
	// Blocks end where a block of the drive ends, because it always erases whole ones.
	QVector<Extent> pieces;
	quint64 total = 0;
	for (const auto &extent : extents) {
		for (auto start = extent.start; start < extent.end();) {
			const auto next = ((offset + start) / quint64(BlockSize) + 1) * quint64(BlockSize) - offset;
			const auto end = qMin(next, extent.end());
			pieces.append({start, end - start});
			start = end;
		}
		total += extent.size;
	}
	reporter.log(QStringLiteral("Writing %1 bytes in %2 parts").arg(total).arg(extents.size()));

	const auto transfer = [&](int source, quint64 sourceOffset, const std::function<void(const char *, const Extent &)> &seen,
			const std::function<void(const Block &, const Extent &)> &use) {
		auto next = 0;
		ReadAhead reader([&](char *data) -> qint64 {
			if (next == pieces.size())
				return 0;
			const auto &piece = pieces[next++];
			if (readFully(reporter, source, data, qint64(piece.size), sourceOffset + piece.start) != qint64(piece.size))
				throw makeError("drive", QStringLiteral("The data ends at %1").arg(piece.start));
			// From the start, because the cache keeps large pieces that reach beyond the end of a part.
			dropCache(source, 0, qint64(sourceOffset + piece.start + piece.size));
			seen(data, piece);
			return qint64(piece.size);
		});
		Block block;
		for (auto current = 0; reader.take(block); ++current) {
			reporter.checkCancelled();
			use(block, pieces[current]);
			reader.giveBack(std::move(block));
		}
	};
	quint64 done = 0;
	const auto advance = [&](qint64 size) {
		done += quint64(size);
		reporter.progress(double(done) / double(qMax<quint64>(total, 1)), {}, done, total);
	};

	BlockCheck check;
	{
		const auto device = target.openExclusive(O_WRONLY | O_DIRECT);
		transfer(file, 0, [&](const char *data, const Extent &piece) { check.add(data, qint64(piece.size)); }, [&](const Block &block, const Extent &piece) {
			writeInSteps(reporter, device.get(), block, offset + piece.start, advance);
		});
		if (fsync(device.get()) != 0)
			throw driveError(QStringLiteral("Write the last data"));
	}
	if (!verify)
		return;
	reporter.begin(QStringLiteral("verify"));
	done = 0;
	const auto device = target.openExclusive(O_RDONLY | O_DIRECT);
	transfer(device.get(), offset, [&](const char *data, const Extent &piece) { check.compare(data, qint64(piece.size), offset + piece.start); }, [&](const Block &block, const Extent &) {
		reporter.addBytes(quint64(block.size));
		advance(block.size);
	});
	check.finish();
	reporter.log(QStringLiteral("The drive holds what was written"));
}

void searchBadBlocks(Target &target, int passes, Reporter &reporter)
{
	const quint64 unit = 4096;
	const unsigned char fills[] = {0xaa, 0x55, 0xff, 0x00};
	target.wipe();
	reporter.begin(QStringLiteral("badblocks"));
	const auto total = target.size() / unit * unit;
	const auto device = target.openExclusive(O_RDWR | O_DIRECT);
	const auto pattern = makeBuffer(size_t(BlockSize));
	const auto actual = makeBuffer(size_t(BlockSize));
	quint64 bad = 0;
	quint64 firstBad = total;
	// The distance between where data was written and where it turned up, 0 if it never did.
	quint64 distance = 0;

	for (auto pass = 0; pass < passes; ++pass) {
		// Each unit starts with its own address, which shows when a drive stores data in the wrong place.
		const auto prepare = [&](quint64 offset, qint64 size) {
			memset(pattern.get(), fills[pass % 4], size_t(size));
			for (qint64 i = 0; i < size; i += qint64(unit)) {
				const quint64 tag[] = {offset + quint64(i), ~(offset + quint64(i)) ^ quint64(pass)};
				memcpy(pattern.get() + i, tag, sizeof(tag));
			}
		};
		for (const auto reading : {false, true}) {
			for (quint64 offset = 0; offset < total;) {
				reporter.checkCancelled();
				const auto size = qMin<qint64>(BlockSize, qint64(total - offset));
				prepare(offset, size);
				if (!reading) {
					// A block that cannot be written also fails when it is read.
					if (pwrite(device.get(), pattern.get(), size_t(size), off_t(offset)) != size && (errno == ENODEV || errno == ENXIO))
						throw driveError(QStringLiteral("Write at %1").arg(offset));
				} else if (pread(device.get(), actual.get(), size_t(size), off_t(offset)) != size
						|| memcmp(actual.get(), pattern.get(), size_t(size)) != 0) {
					for (qint64 i = 0; i < size; i += qint64(unit)) {
						const auto count = pread(device.get(), actual.get(), size_t(unit), off_t(offset) + i);
						if (count < 0 && (errno == ENODEV || errno == ENXIO))
							throw driveError(QStringLiteral("Read at %1").arg(offset));
						if (count == qint64(unit) && memcmp(actual.get(), pattern.get() + i, unit) == 0)
							continue;
						quint64 tag[2];
						memcpy(tag, actual.get(), sizeof(tag));
						if (count == qint64(unit) && tag[0] != offset + quint64(i) && tag[1] == (~tag[0] ^ quint64(pass)))
							distance = std::gcd(distance, tag[0] > offset + quint64(i) ? tag[0] - offset - quint64(i) : offset + quint64(i) - tag[0]);
						++bad;
						firstBad = qMin(firstBad, offset + quint64(i));
					}
				}
				offset += quint64(size);
				reporter.addBytes(quint64(size));
				reporter.progress((pass + (double(offset) / double(total) + (reading ? 1 : 0)) / 2) / passes);
			}
			if (!reading)
				fsync(device.get());
		}
		reporter.log(QStringLiteral("Pass %1: %2 bad blocks of 4 KB").arg(pass + 1).arg(bad));
		if (bad > 0)
			break;
	}
	// Some fake drives start again at the beginning when they are full, others lose everything that follows.
	const auto losesEnd = bad > 1 && firstBad > 0 && bad == (total - firstBad) / unit;
	if (distance > 0 || losesEnd)
		throw makeError("fake-size", QStringLiteral("The drive cannot hold what it claims"), {{"size", QString::number(firstBad > 0 ? firstBad : distance)}});
	if (bad > 0)
		throw makeError("bad-blocks", QStringLiteral("The first one is at %1").arg(firstBad), {{"count", QString::number(bad)}});
}

void saveDrive(Target &target, int output, bool compress, Reporter &reporter)
{
	reporter.begin(QStringLiteral("save"));
	const auto device = target.openExclusive(O_RDONLY | O_DIRECT);
	quint64 offset = 0;
	ReadAhead source([&](char *data) {
		const auto count = readFully(reporter, device.get(), data, BlockSize, offset);
		offset += quint64(count);
		return count;
	});

	const std::unique_ptr<archive, int (*)(archive *)> packer(compress ? archive_write_new() : nullptr, archive_write_free);
	const auto packerError = [&] {
		const auto number = archive_errno(packer.get());
		return makeError(number == ENOSPC ? "output-space" : "output", QString::fromUtf8(archive_error_string(packer.get())));
	};
	if (compress) {
		archive_write_set_format_raw(packer.get());
		archive_write_add_filter_zstd(packer.get());
		archive_write_set_bytes_in_last_block(packer.get(), 1);
		const std::unique_ptr<archive_entry, void (*)(archive_entry *)> entry(archive_entry_new(), archive_entry_free);
		archive_entry_set_pathname(entry.get(), "drive");
		archive_entry_set_filetype(entry.get(), AE_IFREG);
		if (archive_write_open_fd(packer.get(), output) != ARCHIVE_OK || archive_write_header(packer.get(), entry.get()) != ARCHIVE_OK)
			throw packerError();
	}
	Block block;
	quint64 done = 0;
	qint64 flushed = 0;
	while (source.take(block)) {
		reporter.checkCancelled();
		if (compress) {
			for (qint64 part = 0; part < block.size;) {
				const auto count = archive_write_data(packer.get(), block.data.get() + part, size_t(block.size - part));
				if (count <= 0)
					throw packerError();
				part += count;
			}
		} else {
			for (qint64 part = 0; part < block.size;) {
				const auto count = write(output, block.data.get() + part, size_t(block.size - part));
				if (count <= 0)
					throw makeError(errno == ENOSPC ? "output-space" : "output", QString::fromLocal8Bit(strerror(errno)));
				part += count;
			}
		}
		const auto written = qint64(lseek(output, 0, SEEK_CUR));
		if (written - flushed >= FlushSize) {
			if (!writeOut(output, flushed, written - flushed))
				throw makeError(errno == ENOSPC ? "output-space" : "output", QString::fromLocal8Bit(strerror(errno)));
			flushed = written;
		}
		done += quint64(block.size);
		reporter.addBytes(quint64(block.size));
		reporter.progress(double(done) / double(target.size()));
		source.giveBack(std::move(block));
	}
	if (done != target.size())
		throw makeError("drive", QStringLiteral("Read %1 of %2 bytes").arg(done).arg(target.size()));
	if (compress && archive_write_close(packer.get()) != ARCHIVE_OK)
		throw packerError();
	if (fsync(output) != 0)
		throw makeError(errno == ENOSPC ? "output-space" : "output", QString::fromLocal8Bit(strerror(errno)));
	reporter.log(QStringLiteral("Saved %1 bytes").arg(done));
}

} // namespace lifus
