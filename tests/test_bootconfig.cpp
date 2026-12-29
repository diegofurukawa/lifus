// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/BootConfig.h"

#include <QtTest>

using namespace lifus;

class TestBootConfig : public QObject
{
	Q_OBJECT
private:
	static QByteArray change(const QByteArray &text, PersistenceKind persistence)
	{
		return changeBootConfig(text, {{}, {}, persistence});
	}
	static QByteArray rename(const QByteArray &text, const QString &from, const QString &to)
	{
		return changeBootConfig(text, {from, to, PersistenceKind::None});
	}

private slots:
	void addsPersistence_data()
	{
		QTest::addColumn<int>("kind");
		QTest::addColumn<QByteArray>("before");
		QTest::addColumn<QByteArray>("after");
		const auto casper = int(PersistenceKind::Casper);
		const auto live = int(PersistenceKind::DebianLive);
		QTest::newRow("ubuntu") << casper << QByteArray("\tlinux\t/casper/vmlinuz  --- quiet splash")
			<< QByteArray("\tlinux\t/casper/vmlinuz persistent  --- quiet splash");
		QTest::newRow("old ubuntu") << casper << QByteArray("linux /casper/vmlinuz file=/cdrom/preseed/ubuntu.seed maybe-ubiquity quiet")
			<< QByteArray("linux /casper/vmlinuz persistent file=/cdrom/preseed/ubuntu.seed  quiet");
		QTest::newRow("mint") << casper << QByteArray("  linux /casper/vmlinuz boot=casper uuid=1 quiet")
			<< QByteArray("  linux /casper/vmlinuz boot=casper persistent uuid=1 quiet");
		QTest::newRow("mint bios") << casper << QByteArray("  append  boot=casper initrd=/casper/initrd.lz")
			<< QByteArray("  append  boot=casper persistent initrd=/casper/initrd.lz");
		QTest::newRow("debian") << live << QByteArray("linux /live/vmlinuz boot=live components")
			<< QByteArray("linux /live/vmlinuz boot=live persistence components");
		QTest::newRow("done before") << live << QByteArray("linux /live/vmlinuz boot=live persistence")
			<< QByteArray("linux /live/vmlinuz boot=live persistence");
		QTest::newRow("initrd stays") << casper << QByteArray("initrd /casper/initrd") << QByteArray("initrd /casper/initrd");
		QTest::newRow("comment stays") << casper << QByteArray("# linux /casper/vmlinuz") << QByteArray("# linux /casper/vmlinuz");
	}
	void addsPersistence()
	{
		QFETCH(int, kind);
		QFETCH(QByteArray, before);
		QFETCH(QByteArray, after);
		QCOMPARE(change(before, PersistenceKind(kind)), after);
	}
	void changesTheName()
	{
		QCOMPARE(rename("search --no-floppy --set=root -l 'Fedora-WS-Live-43'", "Fedora-WS-Live-43", "FEDORA-WS-L"),
			QByteArray("search --no-floppy --set=root -l 'FEDORA-WS-L'"));
		QCOMPARE(rename("\tlinux /images/vmlinuz root=live:CDLABEL=Fedora-WS-Live-43 rd.live.image", "Fedora-WS-Live-43", "FEDORA-WS-L"),
			QByteArray("\tlinux /images/vmlinuz root=live:CDLABEL=FEDORA-WS-L rd.live.image"));
		QCOMPARE(rename("append root=live:CDLABEL=My\\x20Linux\\x201 ro", "My Linux 1", "MY LINUX"),
			QByteArray("append root=live:CDLABEL=MY\\x20LINUX ro"));
		QCOMPARE(rename("options archisolabel=ARCH_202612", "ARCH_202612", "ARCH"), QByteArray("options archisolabel=ARCH"));
	}
	void keepsPathsThatLookLikeTheName()
	{
		QCOMPARE(rename("linux /live/vmlinuz boot=live", "live", "GPARTED"), QByteArray("linux /live/vmlinuz boot=live"));
	}
	void cleansVolumeNames()
	{
		QCOMPARE(volumeLabel("Linux Mint 22.3 Cinnamon", FileSystem::Fat32), QStringLiteral("LINUX MINT"));
		QCOMPARE(volumeLabel(QString::fromUtf8("Edição"), FileSystem::Fat32), QStringLiteral("EDICAO"));
		QCOMPARE(volumeLabel("A*B/C", FileSystem::Fat32), QStringLiteral("A_B_C"));
		QCOMPARE(volumeLabel("Windows 11 25H2", FileSystem::Ntfs), QStringLiteral("Windows 11 25H2"));
		QCOMPARE(volumeLabel("a:b", FileSystem::ExFat), QStringLiteral("ab"));
		QCOMPARE(volumeLabel("Pop OS 26.04", FileSystem::Fat32, true), QStringLiteral("POP_OS_26_0"));
		QCOMPARE(volumeLabel("Linux Mint 22.3", FileSystem::Fat32, true), QStringLiteral("LINUX_MINT"));
		QCOMPARE(volumeLabel("Pop OS 26.04", FileSystem::Ntfs, true), QStringLiteral("Pop_OS_26.04"));
		QVERIFY(volumeLabel(QString(40, 'x'), FileSystem::Ext4).size() <= 16);
	}
};

QTEST_GUILESS_MAIN(TestBootConfig)
#include "test_bootconfig.moc"
