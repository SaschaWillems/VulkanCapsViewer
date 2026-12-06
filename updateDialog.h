/*
*
* Vulkan hardware capability viewer
*
* Application update dialog
*
* Copyright (C) 2016-2026 by Sascha Willems (www.saschawillems.de)
*
* This code is free software, you can redistribute it and/or
* modify it under the terms of the GNU Lesser General Public
* License version 3 as published by the Free Software Foundation.
*
* Please review the following information to ensure the GNU Lesser
* General Public License version 3 requirements will be met:
* http://opensource.org/licenses/lgpl-3.0.html
*
* The code is distributed WITHOUT ANY WARRANTY; without even the
* implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
* PURPOSE.  See the GNU LGPL 3.0 for more details.
*
*/

#pragma once

#include <QDialog>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTextEdit>
#include "appUpdater.h"

class UpdateDialog : public QDialog
{
	Q_OBJECT

public:
	UpdateDialog(QWidget* parent, AppUpdater* updater, const UpdateInfo& info);
	~UpdateDialog() override = default;

protected:
	void reject() override;

private Q_SLOTS:
	void slotStartUpdate();
	void slotCancelOrClose();
	void slotDownloadProgress(qint64 bytesReceived, qint64 bytesTotal);
	void slotDownloadFinished(const QString& filePath);
	void slotDownloadFailed(const QString& error);

private:
	AppUpdater* appUpdater = nullptr;
	UpdateInfo updateInfo;
	QLabel* labelStatus = nullptr;
	QTextEdit* textNotes = nullptr;
	QProgressBar* progressBar = nullptr;
	QPushButton* buttonUpdate = nullptr;
	QPushButton* buttonCancel = nullptr;
	bool isDownloading = false;
};
