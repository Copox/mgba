/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "PatchView.h"

#include "moc_PatchView.cpp"

#include "ConfigController.h"
#include "CoreController.h"
#include "GBAApp.h"
#include "PatchListStore.h"

#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

using namespace QGBA;

PatchView::PatchView(std::shared_ptr<CoreController> controller, ConfigController* config, QWidget* parent)
	: QWidget(parent)
	, m_controller(controller)
	, m_config(config)
	, m_model(this)
{
	setWindowTitle(tr("Soft Patches"));
	setAttribute(Qt::WA_DeleteOnClose);
	resize(680, 430);

	QVBoxLayout* layout = new QVBoxLayout(this);
	m_listLabel = new QLabel(this);
	m_listLabel->setWordWrap(true);
	m_listLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_listLabel);

	QHBoxLayout* body = new QHBoxLayout();
	m_list = new QTreeView(this);
	m_list->setModel(&m_model);
	m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setAlternatingRowColors(true);
	m_list->setRootIsDecorated(false);
	m_list->header()->setStretchLastSection(true);
	m_list->header()->setSectionResizeMode(PatchListModel::COL_NAME, QHeaderView::Stretch);
	m_list->setColumnWidth(PatchListModel::COL_ENABLED, 38);
	m_list->setColumnWidth(PatchListModel::COL_ORDER, 52);
	m_list->setColumnWidth(PatchListModel::COL_TYPE, 58);
	m_list->setColumnWidth(PatchListModel::COL_STATUS, 90);
	body->addWidget(m_list, 1);

	QVBoxLayout* controls = new QVBoxLayout();
	QPushButton* add = new QPushButton(tr("Add Patches..."), this);
	m_remove = new QPushButton(tr("Remove Selected"), this);
	m_up = new QPushButton(tr("Move Up"), this);
	m_down = new QPushButton(tr("Move Down"), this);
	controls->addWidget(add);
	controls->addWidget(m_remove);
	controls->addWidget(m_up);
	controls->addWidget(m_down);
	controls->addSpacing(8);
	controls->addWidget(new QLabel(tr("Selected patch"), this));
	m_details = new QLabel(this);
	m_details->setWordWrap(true);
	m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	m_details->setMinimumWidth(210);
	controls->addWidget(m_details, 1);
	body->addLayout(controls);
	layout->addLayout(body, 1);

	QLabel* hint = new QLabel(tr("Patches are validated against the original ROM and applied from top to bottom. "
		"Only enabled patches participate. A later patch overrides overlapping changes."), this);
	hint->setWordWrap(true);
	layout->addWidget(hint);

	QHBoxLayout* buttons = new QHBoxLayout();
	buttons->addStretch(1);
	m_revert = new QPushButton(tr("Revert Changes"), this);
	m_apply = new QPushButton(tr("Apply and Restart"), this);
	m_apply->setDefault(true);
	buttons->addWidget(m_revert);
	buttons->addWidget(m_apply);
	layout->addLayout(buttons);

	connect(add, &QPushButton::clicked, this, &PatchView::choosePatches);
	connect(m_remove, &QPushButton::clicked, this, &PatchView::removeSelected);
	connect(m_up, &QPushButton::clicked, this, &PatchView::moveSelectedUp);
	connect(m_down, &QPushButton::clicked, this, &PatchView::moveSelectedDown);
	connect(m_revert, &QPushButton::clicked, this, &PatchView::revert);
	connect(m_apply, &QPushButton::clicked, this, &PatchView::apply);
	connect(&m_model, &PatchListModel::changed, this, &PatchView::markDirty);
	connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PatchView::updateDetails);
	connect(m_list->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &PatchView::updateDetails);

	reload();
}

QString PatchView::listPath() const {
	return PatchListStore::listPath(m_controller->baseDirectory(), QFileInfo(m_controller->path()).fileName(), m_config);
}

QList<int> PatchView::selectedRows() const {
	QList<int> rows;
	for (const QModelIndex& index : m_list->selectionModel()->selectedRows()) {
		if (!rows.contains(index.row())) {
			rows.append(index.row());
		}
	}
	std::sort(rows.begin(), rows.end());
	return rows;
}

void PatchView::refreshLabels() {
	QString format = m_model.format() == mPATCH_CHAIN_NONE
		? tr("none")
		: QString::fromLatin1(mPatchChainFormatName(m_model.format()));
	m_listLabel->setText(tr("Format: %1    List: %2").arg(format, QDir::toNativeSeparators(listPath())));
	m_remove->setEnabled(!selectedRows().isEmpty());
	m_up->setEnabled(selectedRows().size() == 1 && selectedRows().first() > 0);
	m_down->setEnabled(selectedRows().size() == 1 && selectedRows().first() + 1 < m_model.rowCount());
	m_revert->setEnabled(m_dirty);
}

void PatchView::reload() {
	m_loading = true;
	QString path = listPath();
	QString error;
	PatchListData data;
	if (QFileInfo::exists(path)) {
		if (PatchListStore::read(path, &data, &error)) {
			m_model.setEntries(data.format, data.patches);
		} else {
			m_model.clear();
			QMessageBox::warning(this, windowTitle(), error);
		}
	} else {
		m_model.clear();
	}
	m_loading = false;
	m_dirty = false;
	refreshLabels();
	updateDetails();
}

void PatchView::markDirty() {
	if (m_loading) {
		return;
	}
	m_dirty = true;
	refreshLabels();
}

void PatchView::choosePatches() {
	QString sourceDir = m_config ? m_config->getOption("patchPath") : QString();
	if (sourceDir.isEmpty()) {
		sourceDir = m_controller->baseDirectory();
	}
	QStringList paths = GBAApp::app()->getOpenFileNames(this, tr("Select patches"),
		tr("Patch files (*.bps *.ups *.ips)"), sourceDir);
	if (!paths.isEmpty()) {
		addPatchPaths(paths);
	}
}

void PatchView::addPatchPaths(const QStringList& paths) {
	QString error;
	if (!m_model.addPaths(paths, &error)) {
		QMessageBox::warning(this, windowTitle(), error);
	}
	refreshLabels();
	updateDetails();
}

void PatchView::removeSelected() {
	QList<int> rows = selectedRows();
	if (rows.isEmpty()) {
		return;
	}
	QModelIndexList indexes;
	for (int row : rows) {
		indexes.append(m_model.index(row, 0));
	}
	m_model.removeRows(indexes);
	refreshLabels();
	updateDetails();
}

void PatchView::moveSelectedUp() {
	QList<int> rows = selectedRows();
	if (rows.size() != 1 || !m_model.moveRow(rows.first(), -1)) {
		return;
	}
	m_list->selectionModel()->select(m_model.index(rows.first() - 1, 0),
		QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	refreshLabels();
	updateDetails();
}

void PatchView::moveSelectedDown() {
	QList<int> rows = selectedRows();
	if (rows.size() != 1 || !m_model.moveRow(rows.first(), 1)) {
		return;
	}
	m_list->selectionModel()->select(m_model.index(rows.first() + 1, 0),
		QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	refreshLabels();
	updateDetails();
}

void PatchView::updateDetails() {
	QList<int> rows = selectedRows();
	if (rows.size() != 1) {
		m_details->setText(rows.isEmpty() ? tr("No patch selected.") : tr("Multiple patches selected."));
		refreshLabels();
		return;
	}
	PatchEntry entry = m_model.entryAt(rows.first());
	QString details = tr("File: %1\n\nType: %2\nState: %3\n\nPath:\n%4")
		.arg(QFileInfo(entry.path).fileName(), entry.type, entry.status, QDir::toNativeSeparators(entry.path));
	if (!entry.storedSha256.isEmpty()) {
		details += tr("\n\nSaved SHA-256:\n%1").arg(entry.storedSha256);
	}
	if (!entry.currentSha256.isEmpty() && entry.currentSha256 != entry.storedSha256) {
		details += tr("\n\nCurrent SHA-256:\n%1").arg(entry.currentSha256);
	}
	m_details->setText(details);
	refreshLabels();
}

void PatchView::revert() {
	if (m_dirty && QMessageBox::question(this, windowTitle(), tr("Discard all unapplied changes?")) != QMessageBox::Yes) {
		return;
	}
	reload();
}

void PatchView::apply() {
	if (m_dirty && !m_controller->hasStarted()) {
		QMessageBox::warning(this, windowTitle(), tr("The game has not started yet."));
		return;
	}
	QStringList paths;
	QVector<PatchEntry> entries = m_model.entries();
	for (const PatchEntry& entry : entries) {
		if (entry.enabled) {
			paths.append(entry.path);
		}
	}
	if (QMessageBox::question(this, windowTitle(),
		tr("Apply this patch list and restart the game?\n\nUnsaved progress may be lost, and old save states may not be compatible."),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
		return;
	}
	QString error;
	if (!m_controller->applyPatchFiles(m_model.format(), paths, &error)) {
		for (int i = 0; i < entries.size(); ++i) {
			if (entries[i].enabled) {
				m_model.setRowStatus(i, tr("Failed"), false);
			}
		}
		QMessageBox::critical(this, windowTitle(), tr("The patch list was not applied:\n\n%1").arg(error));
		refreshLabels();
		updateDetails();
		return;
	}
	QByteArray original = m_controller->patchOriginalRom();
	if (original.isEmpty()) {
		QMessageBox::warning(this, windowTitle(), tr("The patches were applied, but the original ROM identity could not be read."));
		return;
	}
	PatchListData data;
	data.format = m_model.format();
	data.romSha1 = QString::fromLatin1(PatchListStore::sha1Hex(original));
	data.romSize = original.size();
	for (int i = 0; i < entries.size(); ++i) {
		PatchEntry entry = entries[i];
		entry.type = QString::fromLatin1(mPatchChainFormatName(data.format));
		bool ok = false;
		QString hash = QString::fromLatin1(PatchListStore::fileSha256(entry.path, &ok));
		if (!ok) {
			entry.status = tr("Missing");
			entry.valid = false;
		} else {
			entry.currentSha256 = hash;
			if (entry.enabled) {
				entry.storedSha256 = hash;
			}
			entry.status = tr("Ready");
			entry.valid = true;
			m_model.setRowStatus(i, entry.status, true);
			m_model.setRowHash(i, entry.storedSha256);
		}
		data.patches.append(entry);
	}
	if (!PatchListStore::write(listPath(), data, &error)) {
		QMessageBox::warning(this, windowTitle(), tr("The patches were applied, but the list could not be saved:\n\n%1").arg(error));
		return;
	}
	m_dirty = false;
	m_model.setEntries(data.format, data.patches);
	m_dirty = false;
	refreshLabels();
	updateDetails();
}

void PatchView::closeEvent(QCloseEvent* event) {
	if (m_dirty && QMessageBox::question(this, windowTitle(), tr("Discard all unapplied changes?")) != QMessageBox::Yes) {
		event->ignore();
		return;
	}
	event->accept();
}
