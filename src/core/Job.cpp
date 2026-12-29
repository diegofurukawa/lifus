// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Job.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace lifus {

namespace {

// JSON numbers lose precision above 2^53, so sizes travel as text.
QString fromSize(quint64 size)
{
	return QString::number(size);
}

} // namespace

QByteArray Job::toJson() const
{
	const QJsonObject deviceObject {
		{"path", device.path}, {"name", device.name}, {"size", fromSize(device.size)},
		{"serial", device.serial}, {"sequence", fromSize(device.sequence)}};
	const QJsonObject imageObject {
		{"path", image.path}, {"kind", int(image.kind)}, {"system", image.system}, {"volumeLabel", image.volumeLabel},
		{"size", fromSize(image.size)}, {"compressed", image.compressed}, {"persistence", int(image.persistence)},
		{"windowsBuild", image.windowsBuild}, {"windowsLanguage", image.windowsLanguage},
		{"windowsInstallFile", image.windowsInstallFile}};
	const QJsonObject optionsObject {
		{"mode", int(options.mode)}, {"scheme", int(options.scheme)}, {"fileSystem", int(options.fileSystem)},
		{"label", options.label}, {"persistence", fromSize(options.persistence)}, {"clusterSize", int(options.clusterSize)},
		{"badBlockPasses", options.badBlockPasses}, {"verify", options.verify}, {"editionIndex", options.windows.editionIndex},
		{"bypassRequirements", options.windows.bypassRequirements}};
	return QJsonDocument(QJsonObject {
		{"action", int(action)}, {"device", deviceObject}, {"allowHardDrive", allowHardDrive}, {"image", imageObject},
		{"options", optionsObject}, {"unattend", unattend},
		{"dosKeyboard", dosKeyboard}, {"saveTo", saveTo}}).toJson(QJsonDocument::Compact);
}

Job Job::fromJson(const QByteArray &json)
{
	const auto object = QJsonDocument::fromJson(json).object();
	const auto device = object["device"].toObject();
	const auto image = object["image"].toObject();
	const auto options = object["options"].toObject();
	const auto size = [](const QJsonValue &value) { return value.toString().toULongLong(); };

	Job job;
	job.action = Action(object["action"].toInt());
	job.device.path = device["path"].toString();
	job.device.name = device["name"].toString();
	job.device.size = size(device["size"]);
	job.device.serial = device["serial"].toString();
	job.device.sequence = size(device["sequence"]);
	job.allowHardDrive = object["allowHardDrive"].toBool();
	job.image.path = image["path"].toString();
	job.image.kind = SourceKind(image["kind"].toInt());
	job.image.system = image["system"].toString();
	job.image.volumeLabel = image["volumeLabel"].toString();
	job.image.size = size(image["size"]);
	job.image.compressed = image["compressed"].toBool();
	job.image.persistence = PersistenceKind(image["persistence"].toInt());
	job.image.windowsBuild = image["windowsBuild"].toInt();
	job.image.windowsLanguage = image["windowsLanguage"].toString();
	job.image.windowsInstallFile = image["windowsInstallFile"].toString();
	job.options.mode = WriteMode(options["mode"].toInt());
	job.options.scheme = PartitionScheme(options["scheme"].toInt());
	job.options.fileSystem = FileSystem(options["fileSystem"].toInt());
	job.options.label = options["label"].toString();
	job.options.persistence = size(options["persistence"]);
	job.options.clusterSize = quint32(options["clusterSize"].toInt());
	job.options.badBlockPasses = options["badBlockPasses"].toInt();
	job.options.verify = options["verify"].toBool();
	job.options.windows.editionIndex = options["editionIndex"].toInt();
	job.options.windows.bypassRequirements = options["bypassRequirements"].toBool();
	job.unattend = object["unattend"].toString();
	job.dosKeyboard = object["dosKeyboard"].toString();
	job.saveTo = object["saveTo"].toString();
	return job;
}

} // namespace lifus
