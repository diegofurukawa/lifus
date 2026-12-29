// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Job.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace lifus {

namespace {

// JSON numbers lose precision above 2^53, so sizes travel as text.
QString fromSize(quint64 size)
{
	return QString::number(size);
}

quint64 toSize(const QJsonValue &value)
{
	return value.toString().toULongLong();
}

QJsonObject fromDevice(const DeviceInfo &device)
{
	return {{"path", device.path}, {"name", device.name}, {"size", fromSize(device.size)},
		{"serial", device.serial}, {"sequence", fromSize(device.sequence)}};
}

DeviceInfo toDevice(const QJsonObject &object)
{
	DeviceInfo device;
	device.path = object["path"].toString();
	device.name = object["name"].toString();
	device.size = toSize(object["size"]);
	device.serial = object["serial"].toString();
	device.sequence = toSize(object["sequence"]);
	return device;
}

} // namespace

QByteArray Job::toJson() const
{
	QJsonArray deviceList;
	for (const auto &one : devices)
		deviceList.append(fromDevice(one));
	const QJsonObject imageObject {
		{"path", image.path}, {"kind", int(image.kind)}, {"system", image.system}, {"volumeLabel", image.volumeLabel},
		{"size", fromSize(image.size)}, {"compressed", image.compressed}, {"persistence", int(image.persistence)},
		{"windowsBuild", image.windowsBuild}, {"windowsLanguage", image.windowsLanguage},
		{"windowsInstallFile", image.windowsInstallFile}};
	const QJsonObject optionsObject {
		{"mode", int(options.mode)}, {"scheme", int(options.scheme)}, {"fileSystem", int(options.fileSystem)},
		{"label", options.label}, {"persistence", fromSize(options.persistence)}, {"clusterSize", int(options.clusterSize)},
		{"badBlockPasses", options.badBlockPasses}, {"verify", options.verify}, {"skipUnused", options.skipUnused},
		{"biosOnly", options.biosOnly}, {"oldBiosFixes", options.oldBiosFixes},
		{"validateUefi", options.validateUefi}, {"silentInstall", options.windows.silentInstall}, {"editionIndex", options.windows.editionIndex},
		{"bypassRequirements", options.windows.bypassRequirements}};
	return QJsonDocument(QJsonObject {
		{"action", int(action)}, {"device", fromDevice(device)}, {"devices", deviceList}, {"simultaneous", simultaneous},
		{"allowHardDrive", allowHardDrive}, {"image", imageObject},
		{"options", optionsObject}, {"unattend", unattend}, {"diskCheck", diskCheck},
		{"dosKeyboard", dosKeyboard}, {"saveTo", saveTo}}).toJson(QJsonDocument::Compact);
}

Job Job::fromJson(const QByteArray &json)
{
	const auto object = QJsonDocument::fromJson(json).object();
	const auto image = object["image"].toObject();
	const auto options = object["options"].toObject();

	Job job;
	job.action = Action(object["action"].toInt());
	job.device = toDevice(object["device"].toObject());
	const auto deviceList = object["devices"].toArray();
	for (const auto &one : deviceList)
		job.devices.append(toDevice(one.toObject()));
	job.simultaneous = qMax(1, object["simultaneous"].toInt(1));
	job.allowHardDrive = object["allowHardDrive"].toBool();
	job.image.path = image["path"].toString();
	job.image.kind = SourceKind(image["kind"].toInt());
	job.image.system = image["system"].toString();
	job.image.volumeLabel = image["volumeLabel"].toString();
	job.image.size = toSize(image["size"]);
	job.image.compressed = image["compressed"].toBool();
	job.image.persistence = PersistenceKind(image["persistence"].toInt());
	job.image.windowsBuild = image["windowsBuild"].toInt();
	job.image.windowsLanguage = image["windowsLanguage"].toString();
	job.image.windowsInstallFile = image["windowsInstallFile"].toString();
	job.options.mode = WriteMode(options["mode"].toInt());
	job.options.scheme = PartitionScheme(options["scheme"].toInt());
	job.options.fileSystem = FileSystem(options["fileSystem"].toInt());
	job.options.label = options["label"].toString();
	job.options.persistence = toSize(options["persistence"]);
	job.options.clusterSize = quint32(options["clusterSize"].toInt());
	job.options.badBlockPasses = options["badBlockPasses"].toInt();
	job.options.verify = options["verify"].toBool();
	job.options.skipUnused = options["skipUnused"].toBool();
	job.options.biosOnly = options["biosOnly"].toBool();
	job.options.oldBiosFixes = options["oldBiosFixes"].toBool();
	job.options.validateUefi = options["validateUefi"].toBool();
	job.options.windows.silentInstall = options["silentInstall"].toBool();
	job.options.windows.editionIndex = options["editionIndex"].toInt();
	job.options.windows.bypassRequirements = options["bypassRequirements"].toBool();
	job.unattend = object["unattend"].toString();
	job.diskCheck = object["diskCheck"].toString();
	job.dosKeyboard = object["dosKeyboard"].toString();
	job.saveTo = object["saveTo"].toString();
	return job;
}

} // namespace lifus
