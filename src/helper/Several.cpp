// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Several.h"

#include "helper/Reporter.h"
#include "helper/System.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QSet>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace lifus {

namespace {

struct Child
{
	QString drive;
	pid_t process = -1;
	// Closing it cancels the job.
	Descriptor input;
	Descriptor output;
	QByteArray buffer;
	// Whether the job told how it ended.
	bool ended = false;
	bool worked = false;
};

void report(const QString &drive, QJsonObject object)
{
	object.insert(QStringLiteral("drive"), drive);
	Reporter::send(object);
}

void fail(Child &child, const QString &detail)
{
	child.ended = true;
	report(child.drive, {{"event", "error"}, {"code", "internal"}, {"detail", detail}, {"values", QJsonObject()}});
}

void startChild(Child &child, const QByteArray &job)
{
	// The other children must not inherit these, or closing them here would not reach the child.
	int input[2];
	int output[2];
	if (pipe2(input, O_CLOEXEC) != 0)
		return fail(child, QString::fromLocal8Bit(strerror(errno)));
	const Descriptor childInput(input[0]);
	child.input.reset(input[1]);
	if (pipe2(output, O_CLOEXEC) != 0)
		return fail(child, QString::fromLocal8Bit(strerror(errno)));
	child.output.reset(output[0]);
	const Descriptor childOutput(output[1]);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, childInput.get(), STDIN_FILENO);
	posix_spawn_file_actions_adddup2(&actions, childOutput.get(), STDOUT_FILENO);
	char name[] = "lifus-helper";
	char *arguments[] = {name, nullptr};
	// By its real path the process gets its own name in the lists of the system instead of "exe".
	const auto program = QFile::encodeName(QCoreApplication::applicationFilePath());
	auto error = posix_spawn(&child.process, program.constData(), &actions, nullptr, arguments, environ);
	if (error != 0)
		error = posix_spawn(&child.process, "/proc/self/exe", &actions, nullptr, arguments, environ);
	posix_spawn_file_actions_destroy(&actions);
	if (error != 0) {
		child.process = -1;
		return fail(child, QString::fromLocal8Bit(strerror(error)));
	}
	for (qint64 done = 0; done < job.size();) {
		const auto count = write(child.input.get(), job.constData() + done, size_t(job.size() - done));
		if (count < 0 && errno == EINTR)
			continue;
		// The end of the child tells the rest.
		if (count <= 0)
			return;
		done += count;
	}
}

void passOn(Child &child)
{
	for (auto end = child.buffer.indexOf('\n'); end >= 0; end = child.buffer.indexOf('\n')) {
		const auto object = QJsonDocument::fromJson(child.buffer.left(end)).object();
		child.buffer.remove(0, end + 1);
		const auto event = object["event"].toString();
		if (event == QLatin1String("done"))
			child.ended = child.worked = true;
		else if (event == QLatin1String("error"))
			child.ended = true;
		if (!event.isEmpty())
			report(child.drive, object);
	}
}

} // namespace

bool Several::run(const Job &job)
{
	QSet<QString> paths;
	for (const auto &device : job.devices)
		paths.insert(device.path);
	if (paths.size() != job.devices.size() || job.action != Job::Action::Write || job.allowHardDrive)
		throw makeError("internal", QStringLiteral("These drives cannot be written at the same time"));

	std::vector<Child> children(size_t(job.devices.size()));
	for (auto i = 0; i < job.devices.size(); ++i) {
		auto single = job;
		single.device = job.devices[i];
		single.devices.clear();
		single.simultaneous = job.devices.size();
		children[size_t(i)].drive = single.device.path;
		startChild(children[size_t(i)], single.toJson() + '\n');
	}

	for (auto told = false;;) {
		if (mCancelled && !told) {
			told = true;
			for (auto &child : children)
				child.input.reset();
		}
		std::vector<pollfd> files;
		std::vector<Child *> owners;
		for (auto &child : children) {
			if (child.output.isValid()) {
				files.push_back({child.output.get(), POLLIN, 0});
				owners.push_back(&child);
			}
		}
		if (files.empty())
			break;
		if (poll(files.data(), nfds_t(files.size()), 200) <= 0)
			continue;
		for (size_t i = 0; i < files.size(); ++i) {
			if (files[i].revents == 0)
				continue;
			char data[16384];
			const auto count = read(files[i].fd, data, sizeof(data));
			if (count > 0) {
				owners[i]->buffer.append(data, int(count));
				passOn(*owners[i]);
			} else if (count == 0 || errno != EINTR) {
				owners[i]->output.reset();
			}
		}
	}

	auto worked = true;
	for (auto &child : children) {
		auto status = 0;
		if (child.process > 0) {
			while (waitpid(child.process, &status, 0) < 0 && errno == EINTR) {}
		}
		if (!child.ended)
			fail(child, QStringLiteral("The job for this drive ended with status %1").arg(status));
		worked = worked && child.worked;
	}
	return worked;
}

} // namespace lifus
