/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "PatchListStore.h"

#include "ConfigController.h"

#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QSaveFile>

#include <mgba-util/patch/chain.h>

using namespace QGBA;

QString PatchListStore::directory(const QString& baseDir, ConfigController* config) {
	QString configured = config ? config->getOption("patchListPath") : QString();
	if (configured.isEmpty()) {
		return baseDir;
	}
	if (QDir::isRelativePath(configured)) {
		configured = QDir(ConfigController::configDir()).filePath(configured);
	}
	return QDir(configured).absolutePath();
}

QString PatchListStore::listPath(const QString& baseDir, const QString& romFileName, ConfigController* config) {
	QString stem = QFileInfo(romFileName).completeBaseName();
	return QDir(directory(baseDir, config)).filePath(stem + QStringLiteral(".patches"));
}

QByteArray PatchListStore::sha1Hex(const QByteArray& data) {
	return QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex();
}

QByteArray PatchListStore::sha256Hex(const QByteArray& data) {
	return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

QByteArray PatchListStore::fileSha256(const QString& path, bool* ok) {
	QFile file(path);
	if (ok) {
		*ok = file.open(QIODevice::ReadOnly);
	}
	if (!file.isOpen()) {
		return QByteArray();
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	if (!hash.addData(&file)) {
		if (ok) {
			*ok = false;
		}
		return QByteArray();
	}
	return hash.result().toHex();
}

void PatchListStore::checkEntries(PatchListData* data) {
	for (PatchEntry& entry : data->patches) {
		QFileInfo info(entry.path);
		entry.type = QString::fromLatin1(mPatchChainFormatName(data->format));
		if (!info.exists() || !info.isFile()) {
			entry.status = QObject::tr("Missing");
			entry.valid = false;
			continue;
		}
		bool ok = false;
		entry.currentSha256 = QString::fromLatin1(fileSha256(entry.path, &ok));
		if (!ok) {
			entry.status = QObject::tr("Unreadable");
			entry.valid = false;
		} else if (entry.currentSha256.compare(entry.storedSha256, Qt::CaseInsensitive) != 0) {
			entry.status = QObject::tr("Changed");
			entry.valid = false;
		} else {
			entry.status = QObject::tr("Ready");
			entry.valid = true;
		}
	}
}

bool PatchListStore::read(const QString& path, PatchListData* out, QString* error) {
	if (!out) {
		return false;
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QObject::tr("Could not open patch list %1").arg(path);
		}
		return false;
	}
	QJsonParseError parseError;
	QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
		if (error) {
			*error = QObject::tr("Invalid patch list JSON: %1").arg(parseError.errorString());
		}
		return false;
	}
	QJsonObject object = document.object();
	if (object.value(QStringLiteral("version")).toInt() != 1) {
		if (error) {
			*error = QObject::tr("Unsupported patch list version");
		}
		return false;
	}
	enum mPatchChainFormat format = mPatchChainFormatFromName(object.value(QStringLiteral("format")).toString().toLatin1().constData());
	if (format == mPATCH_CHAIN_UNKNOWN) {
		if (error) {
			*error = QObject::tr("Invalid patch format in list");
		}
		return false;
	}
	QJsonObject rom = object.value(QStringLiteral("rom")).toObject();
	PatchListData result;
	result.format = format;
	result.romSha1 = rom.value(QStringLiteral("sha1")).toString().toLower();
	result.romSize = rom.value(QStringLiteral("size")).toVariant().toLongLong();
	for (const QJsonValue& value : object.value(QStringLiteral("patches")).toArray()) {
		QJsonObject patch = value.toObject();
		PatchEntry entry;
		entry.path = patch.value(QStringLiteral("path")).toString();
		entry.enabled = patch.value(QStringLiteral("enabled")).toBool(true);
		entry.storedSha256 = patch.value(QStringLiteral("sha256")).toString().toLower();
		entry.currentSha256 = entry.storedSha256;
		entry.type = QString::fromLatin1(mPatchChainFormatName(format));
		entry.status = QObject::tr("Ready");
		entry.valid = true;
		if (entry.path.isEmpty()) {
			if (error) {
				*error = QObject::tr("Patch list contains an empty path");
			}
			return false;
		}
		result.patches.append(entry);
	}
	checkEntries(&result);
	*out = result;
	return true;
}

bool PatchListStore::write(const QString& path, const PatchListData& data, QString* error) {
	QDir parent = QFileInfo(path).dir();
	if (!parent.exists() && !parent.mkpath(parent.absolutePath())) {
		if (error) {
			*error = QObject::tr("Could not create patch list directory %1").arg(parent.absolutePath());
		}
		return false;
	}
	QJsonArray patches;
	for (const PatchEntry& entry : data.patches) {
		QJsonObject patch;
		patch.insert(QStringLiteral("path"), QDir::toNativeSeparators(entry.path));
		patch.insert(QStringLiteral("enabled"), entry.enabled);
		patch.insert(QStringLiteral("sha256"), entry.storedSha256);
		patches.append(patch);
	}
	QJsonObject rom;
	rom.insert(QStringLiteral("sha1"), data.romSha1);
	rom.insert(QStringLiteral("size"), data.romSize);
	QJsonObject object;
	object.insert(QStringLiteral("version"), 1);
	object.insert(QStringLiteral("format"), QString::fromLatin1(mPatchChainFormatName(data.format)));
	object.insert(QStringLiteral("rom"), rom);
	object.insert(QStringLiteral("patches"), patches);
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = QObject::tr("Could not write patch list %1").arg(path);
		}
		return false;
	}
	file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
	if (!file.commit()) {
		if (error) {
			*error = QObject::tr("Could not save patch list %1").arg(path);
		}
		return false;
	}
	return true;
}
