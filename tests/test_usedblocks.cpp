// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Format.h"
#include "core/UsedBlocks.h"

#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

using namespace lifus;

class TestUsedBlocks : public QObject
{
	Q_OBJECT
private:
	QTemporaryDir mFolder;
	QString mImage;

	static bool shell(const QString &command)
	{
		QProcess process;
		auto environment = QProcessEnvironment::systemEnvironment();
		environment.insert(QStringLiteral("PATH"), environment.value(QStringLiteral("PATH")) + QStringLiteral(":/usr/sbin:/sbin"));
		process.setProcessEnvironment(environment);
		process.start(QStringLiteral("sh"), {QStringLiteral("-ec"), command});
		return process.waitForFinished(60000) && process.exitCode() == 0;
	}
	// A disk with a FAT partition of 32 MB and an ext4 partition of 400 MB with a file of 20 MB.
	bool create(const QString &table, const QString &options)
	{
		mImage = mFolder.filePath(QStringLiteral("disk.img"));
		return shell(QStringLiteral("cd %1; rm -rf disk.img part.img files; mkdir files; head -c 20000000 /dev/urandom > files/data;"
			"truncate -s 400M part.img; mke2fs -q -t ext4 -d files %3 part.img; truncate -s 440M disk.img;"
			"printf 'label: %2\\nstart=2048, size=65536\\nstart=67584, size=819200\\n' | sfdisk -q disk.img;"
			"dd if=part.img of=disk.img bs=1M seek=33 conv=notrunc,sparse status=none").arg(mFolder.path(), table, options));
	}
	QVector<Extent> used()
	{
		QFile file(mImage);
		return file.open(QIODevice::ReadOnly) ? usedExtents(file.handle()) : QVector<Extent>();
	}
	// Changes bytes of the superblock of the ext4 partition.
	void patch(qint64 offset, const QByteArray &bytes)
	{
		QFile file(mImage);
		QVERIFY(file.open(QIODevice::ReadWrite));
		file.seek(33 * qint64(MiB) + offset);
		QCOMPARE(file.write(bytes), bytes.size());
	}

private slots:
	void findsFreeSpace_data()
	{
		QTest::addColumn<QString>("table");
		QTest::addColumn<QString>("options");
		QTest::newRow("mbr") << "dos" << "";
		QTest::newRow("gpt") << "gpt" << "";
		QTest::newRow("blocks of 1 KB") << "dos" << "-b 1024";
		QTest::newRow("32 bit") << "dos" << "-O ^64bit,^metadata_csum";
		QTest::newRow("no groups without a list") << "dos" << "-O ^uninit_bg,^metadata_csum";
	}
	void findsFreeSpace()
	{
		QFETCH(QString, table);
		QFETCH(QString, options);
		if (!create(table, options))
			QSKIP("mke2fs or sfdisk is missing");
		const auto extents = used();
		QVERIFY(!extents.isEmpty());
		quint64 size = 0;
		quint64 position = 0;
		for (const auto &extent : extents) {
			QVERIFY(extent.start >= position && extent.size > 0);
			position = extent.end();
			size += extent.size;
		}
		// The FAT partition is always copied, and so are the file and the tables.
		QCOMPARE(extents.first().start, quint64(0));
		QVERIFY(extents.first().size >= 33 * MiB);
		QVERIFY(size > 52 * MiB);
		QVERIFY2(size < 150 * MiB, qPrintable(QString::number(size)));
		QFile file(mImage);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(unusedSize(file.handle()), 440 * MiB - size);

		// A copy on a drive full of old data has to be a healthy file system with the same files.
		QVERIFY(shell(QStringLiteral("cd %1; yes old | head -c 440M > copy.img").arg(mFolder.path())));
		QFile copy(mFolder.filePath(QStringLiteral("copy.img")));
		QVERIFY(copy.open(QIODevice::ReadWrite));
		for (const auto &extent : extents) {
			file.seek(qint64(extent.start));
			copy.seek(qint64(extent.start));
			QCOMPARE(copy.write(file.read(qint64(extent.size))), qint64(extent.size));
		}
		copy.close();
		QVERIFY(shell(QStringLiteral("cd %1; dd if=copy.img of=part2.img bs=1M skip=33 count=400 status=none; e2fsck -fn part2.img;"
			"debugfs -R 'dump data out' part2.img; cmp out files/data").arg(mFolder.path())));
	}
	void copiesEverythingWhenInDoubt()
	{
		if (!create(QStringLiteral("dos"), {}))
			QSKIP("mke2fs or sfdisk is missing");
		QVERIFY(!used().isEmpty());
		const QVector<QPair<qint64, QByteArray>> changes = {
			{0x38, QByteArray("\0\0", 2)}, // Not an ext file system
			{0x3a, QByteArray("\2\0", 2)}, // Has errors
			{0x60, QByteArray("\xff\xff\xff\xff", 4)}, // Unknown features
			{0x60, QByteArray("\xc6\x02\0\0", 4)}, // The journal has to be played back
			{0x64, QByteArray("\0\2\0\0", 4)}, // Clusters
			{0x20, QByteArray("\0\0\0\0", 4)}, // Groups without blocks
			{0x20, QByteArray("\xff\xff\xff\xff", 4)},
			{0x18, QByteArray("\x20\0\0\0", 4)}, // Blocks of 4 TB
			{0x04, QByteArray("\xff\xff\xff\x7f", 4)}, // Larger than its partition
			{0xfe, QByteArray("\xff\xff", 2)}};
		for (const auto &change : changes) {
			QFile file(mImage);
			QVERIFY(file.open(QIODevice::ReadOnly));
			file.seek(33 * qint64(MiB) + 1024 + change.first);
			const auto before = file.read(change.second.size());
			file.close();
			patch(1024 + change.first, change.second);
			QVERIFY2(used().isEmpty(), qPrintable(QStringLiteral("offset %1").arg(change.first)));
			patch(1024 + change.first, before);
		}
		QVERIFY(!used().isEmpty());
		// The number of free blocks does not match the list.
		patch(4096 + 0x0c, "\1");
		QVERIFY(used().isEmpty());
	}
	void copiesCutOffImages()
	{
		if (!create(QStringLiteral("dos"), {}))
			QSKIP("mke2fs or sfdisk is missing");
		QVERIFY(QFile::resize(mImage, 300 * qint64(MiB)));
		QVERIFY(used().isEmpty());
		QVERIFY(QFile::resize(mImage, 100));
		QVERIFY(used().isEmpty());
	}
};

QTEST_GUILESS_MAIN(TestUsedBlocks)
#include "test_usedblocks.moc"
