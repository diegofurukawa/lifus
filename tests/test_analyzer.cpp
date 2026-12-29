// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ImageAnalyzer.h"

#include <QBuffer>
#include <QTemporaryDir>
#include <QtTest>

using namespace lifus;

class TestAnalyzer : public QObject
{
	Q_OBJECT
private:
	static ImageContents contents(const QStringList &paths, bool hybrid = true)
	{
		ImageContents result;
		for (const auto &path : paths)
			result.entries.append({path, 1000, path.endsWith('/'), 0});
		for (auto &entry : result.entries) {
			if (entry.isFolder)
				entry.path.chop(1);
		}
		result.isHybrid = hybrid;
		result.label = QStringLiteral("LABEL_1");
		return result;
	}

private slots:
	void recognizesWindows()
	{
		const auto info = ImageAnalyzer::classify(contents({"bootmgr", "efi/boot/bootx64.efi", "sources/boot.wim", "sources/install.wim"}, false));
		QCOMPARE(info.kind, SourceKind::Windows);
		QVERIFY(info.needsNtfs && info.bootsBios && info.bootsUefi && !info.canBootAsRaw);
		QCOMPARE(info.windowsInstallFile, QStringLiteral("sources/install.wim"));
	}
	void recognizesLinux()
	{
		auto data = contents({"casper/", "casper/vmlinuz", "EFI/BOOT/BOOTX64.EFI", "boot/grub/grub.cfg", ".disk/info"});
		data.texts.insert(QStringLiteral(".disk/info"), "Ubuntu 26.04 LTS \"Resolute Raccoon\" - Release amd64 (20260421)\n");
		const auto info = ImageAnalyzer::classify(data);
		QCOMPARE(info.kind, SourceKind::Linux);
		QCOMPARE(info.system, QStringLiteral("Ubuntu 26.04 LTS"));
		QCOMPARE(info.persistence, PersistenceKind::Casper);
		QVERIFY(info.canBootAsIso && info.canBootAsRaw && info.canPersist);
	}
	void recognizesDebianLive()
	{
		const auto info = ImageAnalyzer::classify(contents({"live/", "live/vmlinuz", "EFI/boot/bootx64.efi", "syslinux/syslinux.cfg"}));
		QCOMPARE(info.persistence, PersistenceKind::DebianLive);
		QCOMPARE(info.system, QStringLiteral("LABEL 1"));
	}
	void suggestsAnExactCopyWhereFilesAreNotEnough()
	{
		QVERIFY(!ImageAnalyzer::classify(contents({"proxmox/", "boot/grub/grub.cfg"})).canBootAsIso);
		auto large = contents({"live/", "live/filesystem.squashfs", "boot/grub/grub.cfg"});
		large.entries[1].size = 5ull << 30;
		const auto info = ImageAnalyzer::classify(large);
		QVERIFY(info.needsNtfs && info.prefersRaw && !info.canPersist);
	}
	void prefersAnExactCopyOfPopOs()
	{
		// The empty file "casper" is not a folder for persistence.
		const auto info = ImageAnalyzer::classify(contents({"casper", "casper_pop-os_26.04/", "EFI/BOOT/BOOTX64.EFI", "boot/grub/grub.cfg"}));
		QVERIFY(info.canBootAsIso && info.canBootAsRaw && info.prefersRaw && !info.canPersist && !info.needsNtfs);
		// It does not start from NTFS, so files that are too large for FAT32 leave only the exact copy.
		QVERIFY(!info.canUseNtfs);
		auto large = contents({"casper_pop-os_30.04/", "casper_pop-os_30.04/filesystem.squashfs", "EFI/BOOT/BOOTX64.EFI", "boot/grub/grub.cfg"});
		large.entries[1].size = 5ull << 30;
		QVERIFY(!ImageAnalyzer::classify(large).canBootAsIso);
	}
	void knowsWhereAnExactCopyStarts_data()
	{
		QTest::addColumn<bool>("code");
		QTest::addColumn<int>("type");
		QTest::addColumn<bool>("gpt");
		QTest::addColumn<bool>("bios");
		QTest::addColumn<bool>("uefi");
		QTest::newRow("both, mbr") << true << 0xef << false << true << true;
		QTest::newRow("both, gpt") << true << 0xee << true << true << true;
		QTest::newRow("bios") << true << 0x17 << false << true << false;
		QTest::newRow("uefi") << false << 0xef << false << false << true;
		QTest::newRow("uefi, gpt") << false << 0xee << true << false << true;
		QTest::newRow("unknown") << false << 0x17 << false << false << false;
	}
	void knowsWhereAnExactCopyStarts()
	{
		QFETCH(bool, code);
		QFETCH(int, type);
		QFETCH(bool, gpt);
		QByteArray data(4096, '\0');
		if (code)
			data[0] = '\x33';
		data[446 + 4] = char(type);
		data[510] = '\x55';
		data[511] = '\xaa';
		if (gpt) {
			data.replace(512, 8, "EFI PART");
			data[512 + 72] = 2;
			data[512 + 80] = 4;
			data[512 + 84] = char(128);
			data.replace(1024 + 128, 16, QByteArray::fromHex("28732ac11ff8d211ba4b00a0c93ec93b"));
		}
		QBuffer file(&data);
		QVERIFY(file.open(QIODevice::ReadOnly));
		auto image = contents({"live/", "EFI/BOOT/BOOTX64.EFI", "boot/grub/grub.cfg"}, false);
		ImageAnalyzer::readStart(file, image);
		QVERIFY(image.isHybrid);
		const auto info = ImageAnalyzer::classify(image);
		QTEST(info.rawBootsBios, "bios");
		QTEST(info.rawBootsUefi, "uefi");
	}
	void refusesImagesThatDoNotStart()
	{
		QCOMPARE(ImageAnalyzer::classify(contents({"music/song.mp3"}, false)).kind, SourceKind::None);
		QCOMPARE(ImageAnalyzer::classify(contents({}, true)).kind, SourceKind::Raw);
	}
	void namesWindowsReleases()
	{
		QCOMPARE(ImageAnalyzer::windowsName(26200), QStringLiteral("Windows 11 25H2"));
		QCOMPARE(ImageAnalyzer::windowsName(19045), QStringLiteral("Windows 10 22H2"));
		QCOMPARE(ImageAnalyzer::windowsName(7601), QStringLiteral("Windows 7"));
	}
	void readsTheListOfEditions()
	{
		const QString xml = QStringLiteral("<WIM><IMAGE INDEX=\"1\"><WINDOWS><ARCH>9</ARCH><LANGUAGES><LANGUAGE>pt-BR</LANGUAGE><DEFAULT>pt-BR"
			"</DEFAULT></LANGUAGES><VERSION><MAJOR>10</MAJOR><BUILD>26200</BUILD></VERSION></WINDOWS><NAME>Windows 11 Home</NAME></IMAGE>"
			"<IMAGE INDEX=\"6\"><NAME>x</NAME><DISPLAYNAME>Windows 11 Pro</DISPLAYNAME></IMAGE></WIM>");
		QByteArray data("\xff\xfe", 2);
		for (const auto character : xml) {
			data.append(char(character.unicode() & 0xff));
			data.append(char(character.unicode() >> 8));
		}
		const auto info = WimInfo::fromXml(data);
		QCOMPARE(info.build, 26200);
		QCOMPARE(info.architecture, QStringLiteral("amd64"));
		QCOMPARE(info.language, QStringLiteral("pt-BR"));
		QCOMPARE(info.editions.size(), 2);
		QCOMPARE(info.editions[1].index, 6);
		QCOMPARE(info.editions[1].name, QStringLiteral("Windows 11 Pro"));
	}
	void survivesDamagedFiles()
	{
		QTemporaryDir folder;
		QString error;
		const auto path = folder.filePath(QStringLiteral("bad.iso"));
		// Claims to be UDF and points outside of the file.
		QByteArray data(300 * 2048, '\xff');
		data.replace(16 * 2048 + 1, 5, "CD001");
		data.replace(17 * 2048 + 1, 5, "NSR02");
		data.replace(256 * 2048, 2, QByteArray("\2\0", 2));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
		file.close();
		QCOMPARE(ImageAnalyzer::analyze(path, error).kind, SourceKind::None);
		QVERIFY(!error.isEmpty());
		QCOMPARE(ImageAnalyzer::analyze(folder.filePath(QStringLiteral("missing")), error).kind, SourceKind::None);
	}
};

QTEST_GUILESS_MAIN(TestAnalyzer)
#include "test_analyzer.moc"
