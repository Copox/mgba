/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QAbstractTableModel>
#include <QStringList>
#include <QVector>

#include <mgba-util/patch/chain.h>

namespace QGBA {

struct PatchEntry {
	QString path;
	bool enabled = true;
	QString storedSha256;
	QString currentSha256;
	QString type;
	QString status;
	bool valid = false;
};

class PatchListModel : public QAbstractTableModel {
Q_OBJECT

public:
	enum Column {
		COL_ENABLED = 0,
		COL_ORDER,
		COL_NAME,
		COL_TYPE,
		COL_STATUS,
		COL_COUNT
	};

	explicit PatchListModel(QObject* parent = nullptr);

	int rowCount(const QModelIndex& parent = QModelIndex()) const override;
	int columnCount(const QModelIndex& parent = QModelIndex()) const override;
	QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
	Qt::ItemFlags flags(const QModelIndex& index) const override;
	bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

	enum mPatchChainFormat format() const { return m_format; }
	bool addPaths(const QStringList& paths, QString* error = nullptr);
	void setEntries(enum mPatchChainFormat format, const QVector<PatchEntry>& entries);
	void clear();
	void removeRows(const QModelIndexList& rows);
	bool moveRow(int row, int delta);
	void setRowStatus(int row, const QString& status, bool valid);
	void setRowHash(int row, const QString& sha256);
	PatchEntry entryAt(int row) const;
	QVector<PatchEntry> entries() const { return m_entries; }
	void setAllHashes(const QVector<QString>& hashes);

signals:
	void changed();

private:
	void updateFormat(enum mPatchChainFormat format);
	static QString formatName(enum mPatchChainFormat format);

	enum mPatchChainFormat m_format = mPATCH_CHAIN_NONE;
	QVector<PatchEntry> m_entries;
};

}
