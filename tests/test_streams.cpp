// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Checksums.h"
#include "core/ImageStream.h"
#include "core/Job.h"

#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

using namespace lifus;

class TestStreams : public QObject
{
	Q_OBJECT
private:
	QTemporaryDir mFolder;
	QByteArray mData;

private slots:
	void initTestCase()
	{
		mData.resize(3000001);
		QRandomGenerator random(1);
		for (auto i = 0; i < mData.size(); ++i)
			mData[i] = char(i % 1000 < 500 ? random.generate() : 0);
		QFile file(mFolder.filePath(QStringLiteral("drive.img")));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(mData);
	}
	void unpacks_data()
	{
		QTest::addColumn<QString>("command");
		QTest::addColumn<bool>("compressed");
		QTest::newRow("plain") << "cp drive.img out" << false;
		QTest::newRow("gz") << "gzip -c drive.img > out" << true;
		QTest::newRow("xz") << "xz -c drive.img > out" << true;
		QTest::newRow("bz2") << "bzip2 -c drive.img > out" << true;
		QTest::newRow("zst") << "zstd -qc drive.img > out" << true;
		QTest::newRow("zip") << "zip -q out.zip drive.img && mv out.zip out" << true;
	}
	void unpacks()
	{
		QFETCH(QString, command);
		QFETCH(bool, compressed);
		QProcess shell;
		shell.setWorkingDirectory(mFolder.path());
		shell.start(QStringLiteral("sh"), {QStringLiteral("-c"), command});
		if (!shell.waitForFinished() || shell.exitCode() != 0)
			QSKIP("The program that packs this format is missing");
		QFile file(mFolder.filePath(QStringLiteral("out")));
		QVERIFY(file.open(QIODevice::ReadOnly));
		ImageStream stream(file.handle());
		QVERIFY2(stream.isOpen(), qPrintable(stream.error()));
		QCOMPARE(stream.isCompressed(), compressed);
		QByteArray result;
		QByteArray buffer(65536, '\0');
		for (;;) {
			const auto count = stream.read(buffer.data(), buffer.size());
			QVERIFY(count >= 0);
			if (count == 0)
				break;
			result += buffer.left(count);
		}
		QVERIFY(result == mData);
	}
	void calculatesKnownChecksums()
	{
		QFile file(mFolder.filePath(QStringLiteral("abc")));
		QVERIFY(file.open(QIODevice::WriteOnly) && file.write("abc") == 3);
		file.close();
		std::atomic<bool> cancelled {false};
		const auto sums = calculateChecksums(file.fileName(), [](qreal) {}, cancelled);
		QCOMPARE(sums.size(), 4);
		QCOMPARE(sums[0].value, QStringLiteral("900150983cd24fb0d6963f7d28e17f72"));
		QCOMPARE(sums[1].value, QStringLiteral("a9993e364706816aba3e25717850c26c9cd0d89d"));
		QCOMPARE(sums[2].value, QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
		QVERIFY(sums[3].value.startsWith(QStringLiteral("ddaf35a193617abacc417349ae204131")));
		cancelled = true;
		QVERIFY(calculateChecksums(file.fileName(), [](qreal) {}, cancelled).isEmpty());
	}
	void keepsTheJobOnItsWay()
	{
		Job job;
		job.device = {QStringLiteral("/dev/sdx"), QStringLiteral("Stick \"1\""), 9007199254740993ull, true, {}, QStringLiteral("S1"), 12};
		job.devices = {job.device, {QStringLiteral("/dev/sdy"), QStringLiteral("B"), 5, true, {}, {}, 13}};
		job.simultaneous = 2;
		job.image.path = QString::fromUtf8("/home/ação/a b.iso");
		job.image.kind = SourceKind::Linux;
		job.image.persistence = PersistenceKind::DebianLive;
		job.options.mode = WriteMode::Raw;
		job.options.persistence = 4000000000ull;
		job.options.fileSystem = FileSystem::Ext4;
		job.options.windows.bypassRequirements = true;
		job.unattend = QStringLiteral("<a>\n</a>");
		QVERIFY(!job.toJson().contains('\n'));
		const auto copy = Job::fromJson(job.toJson());
		QCOMPARE(copy.toJson(), job.toJson());
		QCOMPARE(copy.device.size, job.device.size);
		QCOMPARE(copy.devices.size(), 2);
		QCOMPARE(copy.devices[1].sequence, 13ull);
		QCOMPARE(copy.simultaneous, 2);
		QCOMPARE(copy.image.path, job.image.path);
		QCOMPARE(copy.options.fileSystem, FileSystem::Ext4);
	}
};

QTEST_GUILESS_MAIN(TestStreams)
#include "test_streams.moc"
