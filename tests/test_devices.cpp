// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Devices.h"

#include <QFile>
#include <QtTest>

using namespace lifus;

class TestDevices : public QObject
{
	Q_OBJECT
private:
	// Single quotes keep the test readable.
	static QByteArray json(QByteArray text) { return text.replace('\'', '"'); }
	static QByteArray data()
	{
		QFile file(QStringLiteral(TEST_DATA "/lsblk.json"));
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}
	static QByteArray disk(const QByteArray &fields, const QByteArray &children = {})
	{
		return json("{'blockdevices':[{'name':'sdx','path':'/dev/sdx','type':'disk','size':32000000000,'vendor':'Kingston','model':'DataTraveler',")
			+ fields + json(",'children':[") + children + "]}]}";
	}
	static QByteArray partition(const QByteArray &type, const QByteArray &mountPoint)
	{
		return json("{'name':'sdx1','path':'/dev/sdx1','type':'") + type + json("','size':1000,'label':'A','fstype':'vfat','mountpoints':[")
			+ mountPoint + "]}";
	}
	static Protection protection(const QByteArray &text, const QHash<QString, KernelFacts> &facts = {})
	{
		return Devices::parse(text, facts).value(0).protection;
	}

private slots:
	// A real PC with five hard drives in USB cases that hold data, one stick and an internal disk.
	void onlyOffersTheStickByDefault()
	{
		const auto disks = Devices::parse(data());
		QCOMPARE(disks.size(), 8);
		const auto offered = Devices::offered(disks, false);
		QCOMPARE(offered.size(), 1);
		QCOMPARE(offered[0].path, QStringLiteral("/dev/sdf"));
		QVERIFY(offered[0].removable);
		QCOMPARE(offered[0].partitions.size(), 1);
		QCOMPARE(offered[0].partitions[0].label, QStringLiteral("USB_STRELEC"));
	}
	void offersHardDrivesOnRequestButNeverTheSystem()
	{
		const auto offered = Devices::offered(Devices::parse(data()), true);
		QStringList paths;
		for (const auto &device : offered)
			paths.append(device.path);
		QCOMPARE(paths, QStringList({"/dev/sda", "/dev/sdb", "/dev/sdc", "/dev/sdd", "/dev/sde", "/dev/sdf"}));
		QVERIFY(!offered[0].removable);
		QCOMPARE(offered[0].name, QStringLiteral("WDC WD5000LPCX-24C6HT0"));
		QCOMPARE(offered[0].partitions[0].label, QStringLiteral("VOLUME_0"));
	}
	void protectsDisksInUse()
	{
		const QByteArray stick = json("'rm':true,'ro':false,'tran':'usb'");
		QCOMPARE(protection(disk(stick, partition("part", json("'/media/user/A'")))), Protection::None);
		QCOMPARE(protection(disk(stick, partition("part", json("'/run/media/user/A'")))), Protection::None);
		QCOMPARE(protection(disk(stick, partition("part", "null"))), Protection::None);
		QCOMPARE(protection(disk(stick, partition("part", json("'/'")))), Protection::System);
		QCOMPARE(protection(disk(stick, partition("part", json("'/home'")))), Protection::System);
		// A live system runs from the stick itself.
		QCOMPARE(protection(disk(stick, partition("part", json("'/cdrom'")))), Protection::System);
		QCOMPARE(protection(disk(stick, partition("part", json("'[SWAP]'")))), Protection::InUse);
		QCOMPARE(protection(disk(stick, partition("crypt", "null"))), Protection::InUse);
		QCOMPARE(protection(disk(stick, partition("lvm", "null"))), Protection::InUse);
		QCOMPARE(protection(disk(stick, partition("raid1", "null"))), Protection::InUse);
	}
	void protectsOtherDisks()
	{
		QCOMPARE(protection(disk(json("'rm':false,'ro':false,'tran':'usb'"))), Protection::HardDrive);
		QCOMPARE(protection(disk(json("'rm':true,'ro':true,'tran':'usb'"))), Protection::ReadOnly);
		QCOMPARE(protection(disk(json("'rm':true,'ro':false,'tran':'sata'"))), Protection::NotUsb);
		QCOMPARE(protection(disk(json("'rm':false,'ro':false,'tran':'nvme'"))), Protection::NotUsb);
		QCOMPARE(protection(disk(json("'rm':false,'ro':false,'tran':'mmc'")), {{"sdx", {7, true}}}), Protection::None);
		auto empty = disk(json("'rm':true,'ro':false,'tran':'usb'"));
		empty.replace("32000000000", "0");
		QCOMPARE(protection(empty), Protection::Empty);
	}
	void readsTextNumbersOfOldVersions()
	{
		QCOMPARE(protection(disk(json("'rm':'1','ro':'0','tran':'usb'"))), Protection::None);
		QCOMPARE(protection(disk(json("'rm':'0','ro':'0','tran':'usb'"))), Protection::HardDrive);
	}
	void namesTheDrive()
	{
		QCOMPARE(Devices::parse(disk(json("'rm':true,'tran':'usb'"))).value(0).info.name, QStringLiteral("Kingston DataTraveler"));
		QCOMPARE(Devices::parse(disk(json("'rm':true,'tran':'usb'")), {{"sdx", {42, false}}}).value(0).info.sequence, quint64(42));
	}
	void survivesDamagedOutput()
	{
		QVERIFY(Devices::parse({}).isEmpty());
		QVERIFY(Devices::parse("{\"blockdevices\": 3").isEmpty());
	}
};

QTEST_GUILESS_MAIN(TestDevices)
#include "test_devices.moc"
