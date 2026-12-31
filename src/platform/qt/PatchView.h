/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QWidget>
#include <QList>

#include "PatchListModel.h"

#include <memory>

class QLabel;
class QCloseEvent;
class QPushButton;
class QTreeView;

namespace QGBA {

class ConfigController;
class CoreController;

class PatchView : public QWidget {
Q_OBJECT

public:
	PatchView(std::shared_ptr<CoreController> controller, ConfigController* config, QWidget* parent = nullptr);

	void addPatchPaths(const QStringList& paths);

protected:
	void closeEvent(QCloseEvent* event) override;

private slots:
	void choosePatches();
	void removeSelected();
	void moveSelectedUp();
	void moveSelectedDown();
	void revert();
	void apply();
	void updateDetails();
	void markDirty();

private:
	QString listPath() const;
	void reload();
	QList<int> selectedRows() const;
	void refreshLabels();

	std::shared_ptr<CoreController> m_controller;
	ConfigController* m_config;
	PatchListModel m_model;
	QTreeView* m_list = nullptr;
	QLabel* m_listLabel = nullptr;
	QLabel* m_details = nullptr;
	QPushButton* m_remove = nullptr;
	QPushButton* m_up = nullptr;
	QPushButton* m_down = nullptr;
	QPushButton* m_revert = nullptr;
	QPushButton* m_apply = nullptr;
	bool m_loading = false;
	bool m_dirty = false;
};

}
