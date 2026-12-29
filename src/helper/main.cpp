// SPDX-License-Identifier: GPL-3.0-or-later
// The only part of LiFus that runs as root. It reads one job as a line of JSON and reports in JSON lines.
// It stops when the standard input is closed.
#include "helper/Runner.h"
#include "helper/Several.h"

#include <QCoreApplication>

#include <csignal>
#include <cstdio>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace lifus;

int main(int argc, char **argv)
{
	// Reports go to nobody after the window was closed, which must not end the program halfway.
	std::signal(SIGPIPE, SIG_IGN);
	umask(022);
	QCoreApplication app(argc, argv);
	if (app.arguments().contains(QStringLiteral("--version"))) {
		puts(LIFUS_VERSION);
		return 0;
	}
	Reporter reporter;
	Several several;
	if (geteuid() != 0) {
		reporter.fail(makeError("not-root"));
		return 1;
	}

	QByteArray line;
	char character;
	while (read(STDIN_FILENO, &character, 1) == 1 && character != '\n') {
		if (line.size() > 1024 * 1024)
			return 2;
		line.append(character);
	}
	std::thread([&reporter, &several] {
		char ignored[64];
		while (read(STDIN_FILENO, ignored, sizeof(ignored)) > 0) {}
		reporter.cancel();
		several.cancel();
	}).detach();

	auto result = 0;
	try {
		const auto job = Job::fromJson(line);
		if (job.devices.size() > 1) {
			result = several.run(job) ? 0 : 1;
		} else {
			runJob(job, reporter);
			reporter.finish();
		}
	} catch (const JobError &error) {
		reporter.fail(error);
		result = 1;
	} catch (const std::exception &error) {
		reporter.fail(makeError("internal", QString::fromLocal8Bit(error.what())));
		result = 1;
	}
	// The thread above still uses the reporter, so nothing is destroyed here.
	fflush(stdout);
	_exit(result);
}
