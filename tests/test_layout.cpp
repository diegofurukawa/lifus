// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Format.h"
#include "core/LayoutPlan.h"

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
