/*
*
* Vulkan hardware capability viewer
*
* Application auto-updater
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

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QString>

struct UpdateInfo
{
	QString currentVersion;
	QString latestVersion;
	QString downloadUrl;
	QString releaseNotes;
};

class AppUpdater : public QObject
{
	Q_OBJECT

public:
	explicit AppUpdater(QObject* parent = nullptr);
	~AppUpdater() override;

	void checkForUpdates(const QString& currentVersion, const QString& endpointUrl = QString());
	void downloadUpdate(const UpdateInfo& info);
	void cancelDownload();
	bool applyUpdateAndRestart(QString& errorMessage);

	QString downloadedZipPath() const;

Q_SIGNALS:
	void updateAvailable(const UpdateInfo& info);
	void noUpdateAvailable();
	void checkFailed(const QString& error);
	void downloadProgress(qint64 bytesReceived, qint64 bytesTotal);
	void downloadFinished(const QString& filePath);
	void downloadFailed(const QString& error);

private Q_SLOTS:
	void onCheckReplyFinished();
	void onDownloadReadyRead();
	void onDownloadFinished();

private:
	static bool isNewerVersion(const QString& currentVersion, const QString& remoteVersion);
	static QString defaultEndpointUrl();
	static QString currentPlatformKey();

	QNetworkAccessManager* networkManager = nullptr;
	QNetworkReply* checkReply = nullptr;
	QNetworkReply* downloadReply = nullptr;
	QFile* downloadFile = nullptr;
	QString currentAppVersion;
	QString tempUpdateDir;
	QString zipFilePath;
	bool downloadCancelled = false;
};
