/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "PatchListModel.h"

#include "moc_PatchListModel.cpp"

#include <QColor>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <utility>

using namespace QGBA;

PatchListModel::PatchListModel(QObject* parent)
	: QAbstractTableModel(parent)
{
}

int PatchListModel::rowCount(const QModelIndex& parent) const {
	return parent.isValid() ? 0 : m_entries.size();
}

int PatchListModel::columnCount(const QModelIndex& parent) const {
	return parent.isValid() ? 0 : COL_COUNT;
}

QString PatchListModel::formatName(enum mPatchChainFormat format) {
	return QLatin1String(mPatchChainFormatName(format));
}

QVariant PatchListModel::data(const QModelIndex& index, int role) const {
	if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size()) {
		return QVariant();
	}
	const PatchEntry& entry = m_entries[index.row()];
	if (role == Qt::CheckStateRole && index.column() == COL_ENABLED) {
		return entry.enabled ? Qt::Checked : Qt::Unchecked;
	}
	if (role == Qt::ForegroundRole && !entry.valid) {
		return QColor(Qt::red);
	}
	if (role != Qt::DisplayRole) {
		return QVariant();
	}
	switch (index.column()) {
	case COL_ENABLED:
		return QString();
	case COL_ORDER: {
		if (!entry.enabled) {
			return QStringLiteral("-");
		}
		int order = 0;
		for (int row = 0; row <= index.row(); ++row) {
			if (m_entries[row].enabled) {
				++order;
			}
		}
		return order;
	}
	case COL_NAME:
		return QFileInfo(entry.path).fileName();
	case COL_TYPE:
		return entry.type;
	case COL_STATUS:
		return entry.status;
	default:
		return QVariant();
	}
}

QVariant PatchListModel::headerData(int section, Qt::Orientation orientation, int role) const {
	if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
		return QVariant();
	}
	switch (section) {
	case COL_ENABLED:
		return tr("On");
	case COL_ORDER:
		return tr("Order");
	case COL_NAME:
		return tr("Patch");
	case COL_TYPE:
		return tr("Type");
	case COL_STATUS:
		return tr("Status");
	default:
		return QVariant();
	}
}

Qt::ItemFlags PatchListModel::flags(const QModelIndex& index) const {
	Qt::ItemFlags result = QAbstractTableModel::flags(index);
	if (index.isValid() && index.column() == COL_ENABLED) {
		result |= Qt::ItemIsUserCheckable;
	}
	return result;
}

bool PatchListModel::setData(const QModelIndex& index, const QVariant& value, int role) {
	if (!index.isValid() || index.column() != COL_ENABLED || role != Qt::CheckStateRole ||
	    index.row() < 0 || index.row() >= m_entries.size()) {
		return false;
	}
	bool enabled = value.toInt() == Qt::Checked;
	if (m_entries[index.row()].enabled == enabled) {
		return false;
	}
	m_entries[index.row()].enabled = enabled;
	emit dataChanged(this->index(index.row(), COL_ORDER), this->index(index.row(), COL_STATUS),
		{Qt::DisplayRole, Qt::CheckStateRole});
	emit dataChanged(this->index(0, COL_ORDER), this->index(rowCount() - 1, COL_ORDER), {Qt::DisplayRole});
	emit changed();
	return true;
}

void PatchListModel::updateFormat(enum mPatchChainFormat format) {
	if (m_format == format) {
		return;
	}
	m_format = format;
	emit dataChanged(index(0, COL_TYPE), index(rowCount() - 1, COL_TYPE));
	emit changed();
}

bool PatchListModel::addPaths(const QStringList& paths, QString* error) {
	QVector<PatchEntry> additions;
	enum mPatchChainFormat format = m_format;
	for (const QString& rawPath : paths) {
		QFileInfo info(rawPath);
		QFile file(info.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			if (error) {
				*error = tr("Could not open %1").arg(rawPath);
			}
			return false;
		}
		QByteArray data = file.readAll();
		enum mPatchChainFormat detected = mPatchChainIdentify(data.constData(), data.size());
		if (detected != mPATCH_CHAIN_IPS && detected != mPATCH_CHAIN_UPS && detected != mPATCH_CHAIN_BPS) {
			if (error) {
				*error = tr("%1 is not a supported IPS, UPS, or BPS patch").arg(info.fileName());
			}
			return false;
		}
		if (format == mPATCH_CHAIN_NONE) {
			format = detected;
		} else if (format != detected) {
			if (error) {
				*error = tr("All patches in one list must use %1; %2 is %3")
					.arg(formatName(format), info.fileName(), formatName(detected));
			}
			return false;
		}
		PatchEntry entry;
		entry.path = info.canonicalFilePath();
		if (entry.path.isEmpty()) {
			entry.path = info.absoluteFilePath();
		}
		entry.enabled = true;
		entry.currentSha256 = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
		entry.storedSha256 = entry.currentSha256;
		entry.type = formatName(detected);
		entry.status = tr("Ready");
		entry.valid = true;
		additions.append(entry);
	}
	if (additions.isEmpty()) {
		return true;
	}
	int first = m_entries.size();
	beginInsertRows(QModelIndex(), first, first + additions.size() - 1);
	m_entries += additions;
	endInsertRows();
	enum mPatchChainFormat oldFormat = m_format;
	m_format = format;
	if (oldFormat != format) {
		emit dataChanged(index(0, COL_TYPE), index(rowCount() - 1, COL_TYPE));
	}
	emit changed();
	return true;
}

void PatchListModel::setEntries(enum mPatchChainFormat format, const QVector<PatchEntry>& entries) {
	beginResetModel();
	m_format = format;
	m_entries = entries;
	endResetModel();
	emit changed();
}

void PatchListModel::clear() {
	if (m_entries.isEmpty() && m_format == mPATCH_CHAIN_NONE) {
		return;
	}
	beginResetModel();
	m_entries.clear();
	m_format = mPATCH_CHAIN_NONE;
	endResetModel();
	emit changed();
}

void PatchListModel::removeRows(const QModelIndexList& rows) {
	QList<int> selected;
	for (const QModelIndex& index : rows) {
		if (index.row() >= 0 && index.row() < m_entries.size() && !selected.contains(index.row())) {
			selected.append(index.row());
		}
	}
	std::sort(selected.begin(), selected.end());
	for (int i = selected.size() - 1; i >= 0; --i) {
		beginRemoveRows(QModelIndex(), selected[i], selected[i]);
		m_entries.removeAt(selected[i]);
		endRemoveRows();
	}
	if (m_entries.isEmpty() && !selected.isEmpty()) {
		m_format = mPATCH_CHAIN_NONE;
	}
	if (!selected.isEmpty()) {
		emit changed();
	}
}

bool PatchListModel::moveRow(int row, int delta) {
	int target = row + delta;
	if (row < 0 || row >= m_entries.size() || target < 0 || target >= m_entries.size()) {
		return false;
	}
	beginMoveRows(QModelIndex(), row, row, QModelIndex(), target > row ? target + 1 : target);
	std::swap(m_entries[row], m_entries[target]);
	endMoveRows();
	emit dataChanged(index(0, COL_ORDER), index(rowCount() - 1, COL_ORDER));
	emit changed();
	return true;
}

void PatchListModel::setRowStatus(int row, const QString& status, bool valid) {
	if (row < 0 || row >= m_entries.size()) {
		return;
	}
	m_entries[row].status = status;
	m_entries[row].valid = valid;
	emit dataChanged(index(row, COL_STATUS), index(row, COL_STATUS), {Qt::DisplayRole, Qt::ForegroundRole});
}

void PatchListModel::setRowHash(int row, const QString& sha256) {
	if (row < 0 || row >= m_entries.size()) {
		return;
	}
	m_entries[row].storedSha256 = sha256;
	m_entries[row].currentSha256 = sha256;
}

PatchEntry PatchListModel::entryAt(int row) const {
	if (row < 0 || row >= m_entries.size()) {
		return PatchEntry();
	}
	return m_entries[row];
}

void PatchListModel::setAllHashes(const QVector<QString>& hashes) {
	for (int i = 0; i < m_entries.size() && i < hashes.size(); ++i) {
		m_entries[i].storedSha256 = hashes[i];
		m_entries[i].currentSha256 = hashes[i];
	}
}
