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

#include "updateDialog.h"

#include <QHBoxLayout>
#include <QMessageBox>
#include <QVBoxLayout>

UpdateDialog::UpdateDialog(QWidget* parent, AppUpdater* updater, const UpdateInfo& info)
	: QDialog(parent)
	, appUpdater(updater)
	, updateInfo(info)
{
	setWindowTitle(tr("Update Available"));
	setMinimumWidth(420);

	QVBoxLayout* mainLayout = new QVBoxLayout(this);

	QLabel* labelHeader = new QLabel(
		tr("<b>A new version of Vulkan Hardware Capability Viewer is available!</b><br/><br/>"
		   "Current version: %1<br/>"
		   "New version: <b>%2</b>")
			.arg(updateInfo.currentVersion.toHtmlEscaped(), updateInfo.latestVersion.toHtmlEscaped()),
		this);
	labelHeader->setWordWrap(true);
	mainLayout->addWidget(labelHeader);

	if (!updateInfo.releaseNotes.trimmed().isEmpty()) {
		QLabel* labelNotes = new QLabel(tr("Release notes:"), this);
		mainLayout->addWidget(labelNotes);

		textNotes = new QTextEdit(this);
		textNotes->setReadOnly(true);
		textNotes->setPlainText(updateInfo.releaseNotes);
		textNotes->setMaximumHeight(140);
		mainLayout->addWidget(textNotes);
	}

	progressBar = new QProgressBar(this);
	progressBar->setRange(0, 100);
	progressBar->setValue(0);
	progressBar->setVisible(false);
	mainLayout->addWidget(progressBar);

	labelStatus = new QLabel(this);
	labelStatus->setVisible(false);
	labelStatus->setWordWrap(true);
	mainLayout->addWidget(labelStatus);

	QHBoxLayout* buttonLayout = new QHBoxLayout();
	buttonLayout->addStretch();

	buttonUpdate = new QPushButton(tr("Download && Update"), this);
	buttonUpdate->setDefault(true);
	buttonCancel = new QPushButton(tr("Later"), this);

	buttonLayout->addWidget(buttonUpdate);
	buttonLayout->addWidget(buttonCancel);
	mainLayout->addLayout(buttonLayout);

	connect(buttonUpdate, &QPushButton::clicked, this, &UpdateDialog::slotStartUpdate);
	connect(buttonCancel, &QPushButton::clicked, this, &UpdateDialog::slotCancelOrClose);

	connect(appUpdater, &AppUpdater::downloadProgress, this, &UpdateDialog::slotDownloadProgress);
	connect(appUpdater, &AppUpdater::downloadFinished, this, &UpdateDialog::slotDownloadFinished);
	connect(appUpdater, &AppUpdater::downloadFailed, this, &UpdateDialog::slotDownloadFailed);
}

void UpdateDialog::slotStartUpdate()
{
	if (!appUpdater) {
		return;
	}

	isDownloading = true;
	buttonUpdate->setEnabled(false);
	buttonCancel->setText(tr("Cancel"));
	progressBar->setVisible(true);
	progressBar->setRange(0, 0);
	labelStatus->setVisible(true);
	labelStatus->setText(tr("Starting download..."));

	appUpdater->downloadUpdate(updateInfo);
}

void UpdateDialog::slotCancelOrClose()
{
	reject();
}

void UpdateDialog::reject()
{
	if (isDownloading && appUpdater) {
		appUpdater->cancelDownload();
		isDownloading = false;
	}
	QDialog::reject();
}

void UpdateDialog::slotDownloadProgress(qint64 bytesReceived, qint64 bytesTotal)
{
	if (bytesTotal > 0) {
		progressBar->setRange(0, 100);
		const int percent = static_cast<int>((bytesReceived * 100) / bytesTotal);
		progressBar->setValue(percent);

		const double receivedMb = static_cast<double>(bytesReceived) / (1024.0 * 1024.0);
		const double totalMb = static_cast<double>(bytesTotal) / (1024.0 * 1024.0);
		labelStatus->setText(tr("Downloading update... %1 MB / %2 MB (%3%)")
								 .arg(receivedMb, 0, 'f', 2)
								 .arg(totalMb, 0, 'f', 2)
								 .arg(percent));
	} else {
		progressBar->setRange(0, 0);
		const double receivedMb = static_cast<double>(bytesReceived) / (1024.0 * 1024.0);
		labelStatus->setText(tr("Downloading update... %1 MB").arg(receivedMb, 0, 'f', 2));
	}
}

void UpdateDialog::slotDownloadFinished(const QString& filePath)
{
	Q_UNUSED(filePath);
	isDownloading = false;
	progressBar->setRange(0, 100);
	progressBar->setValue(100);
	labelStatus->setText(tr("Extracting update and restarting..."));

	QString errorMessage;
	if (!appUpdater->applyUpdateAndRestart(errorMessage)) {
		buttonUpdate->setEnabled(true);
		buttonCancel->setText(tr("Close"));
		labelStatus->setText(tr("Update failed: %1").arg(errorMessage));
		QMessageBox::warning(this, tr("Update Failed"), errorMessage);
		return;
	}

	accept();
}

void UpdateDialog::slotDownloadFailed(const QString& error)
{
	isDownloading = false;
	buttonUpdate->setEnabled(true);
	buttonCancel->setText(tr("Close"));
	progressBar->setVisible(false);
	labelStatus->setText(tr("Download failed: %1").arg(error));
	QMessageBox::warning(this, tr("Download Failed"), tr("Failed to download update:\n%1").arg(error));
}
