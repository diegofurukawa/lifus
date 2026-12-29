// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Format.h"
#include "core/Job.h"
#include "core/LayoutPlan.h"
#include "core/Md5List.h"

#include <QtTest>

using namespace lifus;

class TestLayout : public QObject
{
	Q_OBJECT
private:
	static quint64 total(const QVector<PlannedPartition> &plan)
	{
		quint64 result = 0;
		for (const auto &partition : plan)
			result += partition.size;
		return result;
	}

private slots:
	void fillsTheDrive()
	{
		DeviceInfo device;
		device.size = 16 * GB;
		ImageInfo image;
		image.size = 3 * GB;
		image.canPersist = true;
		for (const auto kind : {SourceKind::Windows, SourceKind::Linux, SourceKind::Raw, SourceKind::Format, SourceKind::FreeDos}) {
			image.kind = kind;
			for (const auto mode : {WriteMode::Extract, WriteMode::Raw, WriteMode::WindowsToGo}) {
				for (const auto fileSystem : {FileSystem::Fat32, FileSystem::Ntfs}) {
					WriteOptions options;
					options.mode = mode;
					options.fileSystem = fileSystem;
					options.persistence = kind == SourceKind::Linux ? 2 * GB : 0;
					QCOMPARE(total(planLayout(device, image, options)), device.size);
				}
			}
		}
	}
	void leavesOutUefiForOldPcs()
	{
		DeviceInfo device;
		device.size = 16 * GB;
		ImageInfo image;
		image.kind = SourceKind::Windows;
		image.size = 5 * GB;
		WriteOptions options;
		options.scheme = PartitionScheme::Mbr;
		options.fileSystem = FileSystem::Ntfs;
		QCOMPARE(planLayout(device, image, options).size(), 2);
		options.biosOnly = true;
		QCOMPARE(planLayout(device, image, options).size(), 1);
		QCOMPARE(total(planLayout(device, image, options)), device.size);
	}
	void keepsOptionsOnTheWay()
	{
		Job job;
		job.options.biosOnly = true;
		job.options.oldBiosFixes = true;
		const auto copy = Job::fromJson(job.toJson());
		QVERIFY(copy.options.biosOnly);
		QVERIFY(copy.options.oldBiosFixes);
		QVERIFY(!Job::fromJson(Job().toJson()).options.biosOnly);
	}
	void updatesMd5Lists()
	{
		const QByteArray old(32, 'a');
		const QByteArray sum(16, '\x12');
		const auto list = old + "  ./EFI/BOOT/BOOTX64.EFI\n" + old + " *./boot/grub/grub.cfg\r\n# ./efi/boot/bootx64.efi\nother\n" + old + "  ./casper/a\n";
		const auto result = updateMd5List(list, {{"efi/boot/bootx64.efi", sum}, {"boot/grub/grub.cfg", sum}},
			{{"efi/boot/bootx64.efi", "EFI/BOOT/BOOTX64_original.efi"}});
		QCOMPARE(result, sum.toHex() + "  ./EFI/BOOT/BOOTX64_original.efi\n" + sum.toHex()
			+ " *./boot/grub/grub.cfg\r\n# ./efi/boot/bootx64.efi\nother\n" + old + "  ./casper/a\n");
		QCOMPARE(createMd5List({{"b", sum}, {"a", sum}}, 255), "# md5sum_totalbytes = 0xff\n" + sum.toHex() + "  ./a\n" + sum.toHex() + "  ./b\n");
	}
	void limitsPersistence()
	{
		DeviceInfo device;
		device.size = 16 * GB;
		ImageInfo image;
		image.size = 3 * GB;
		QCOMPARE(maxPersistence(device, image), quint64(0));
		image.canPersist = true;
		QVERIFY(maxPersistence(device, image) > 11 * GB);
		device.size = 3200 * MB;
		QCOMPARE(maxPersistence(device, image), quint64(0));
	}
};

QTEST_GUILESS_MAIN(TestLayout)
#include "test_layout.moc"
