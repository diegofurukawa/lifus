// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ImageAnalyzer.h"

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
		QVERIFY(!ImageAnalyzer::classify(contents({"casper_pop-os_24.04/", "EFI/BOOT/BOOTX64.EFI", "boot/grub/grub.cfg"})).canBootAsIso);
		QVERIFY(!ImageAnalyzer::classify(contents({"proxmox/", "boot/grub/grub.cfg"})).canBootAsIso);
		auto large = contents({"live/", "live/filesystem.squashfs", "boot/grub/grub.cfg"});
		large.entries[1].size = 5ull << 30;
		const auto info = ImageAnalyzer::classify(large);
		QVERIFY(info.needsNtfs && info.prefersRaw && !info.canPersist);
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
