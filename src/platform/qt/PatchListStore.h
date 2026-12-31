/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include "PatchListModel.h"

namespace QGBA {

class ConfigController;

struct PatchListData {
	int version = 1;
	enum mPatchChainFormat format = mPATCH_CHAIN_NONE;
	QString romSha1;
	qint64 romSize = 0;
	QVector<PatchEntry> patches;
};

class PatchListStore {
public:
	static QString directory(const QString& baseDir, ConfigController* config);
	static QString listPath(const QString& baseDir, const QString& romFileName, ConfigController* config);
	static bool read(const QString& path, PatchListData* out, QString* error = nullptr);
	static bool write(const QString& path, const PatchListData& data, QString* error = nullptr);
	static QByteArray sha1Hex(const QByteArray& data);
	static QByteArray sha256Hex(const QByteArray& data);
	static QByteArray fileSha256(const QString& path, bool* ok = nullptr);
	static void checkEntries(PatchListData* data);
};

}
