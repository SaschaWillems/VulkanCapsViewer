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

#include "appUpdater.h"
#include "vulkandatabase.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>
#include <QVersionNumber>

AppUpdater::AppUpdater(QObject* parent)
	: QObject(parent)
{
	networkManager = new QNetworkAccessManager(this);
}

AppUpdater::~AppUpdater()
{
	cancelDownload();
	if (checkReply) {
		checkReply->abort();
		checkReply->deleteLater();
		checkReply = nullptr;
	}
}

QString AppUpdater::defaultEndpointUrl()
{
	QString baseUrl = VulkanDatabase::databaseUrl;
	if (!baseUrl.endsWith('/')) {
		baseUrl += '/';
	}
	return baseUrl + "api/v3/version.php";
}

QString AppUpdater::currentPlatformKey()
{
#if defined(Q_OS_WIN)
	return "windows";
#elif defined(Q_OS_MACOS)
	return "macos";
#elif defined(Q_OS_LINUX)
	return "linux";
#else
	return "unknown";
#endif
}

bool AppUpdater::isNewerVersion(const QString& currentVersion, const QString& remoteVersion)
{
	QString cleanCurrent = currentVersion.trimmed();
	if (cleanCurrent.startsWith('v', Qt::CaseInsensitive)) {
		cleanCurrent = cleanCurrent.mid(1);
	}
	QString cleanRemote = remoteVersion.trimmed();
	if (cleanRemote.startsWith('v', Qt::CaseInsensitive)) {
		cleanRemote = cleanRemote.mid(1);
	}

	QVersionNumber currentVer = QVersionNumber::fromString(cleanCurrent);
	QVersionNumber remoteVer = QVersionNumber::fromString(cleanRemote);

	if (currentVer.isNull() || remoteVer.isNull()) {
		return false;
	}
	return QVersionNumber::compare(remoteVer, currentVer) > 0;
}

void AppUpdater::checkForUpdates(const QString& currentVersion, const QString& endpointUrl)
{
	if (checkReply) {
		checkReply->abort();
		checkReply->deleteLater();
		checkReply = nullptr;
	}

	currentAppVersion = currentVersion;
	const QString urlStr = endpointUrl.isEmpty() ? defaultEndpointUrl() : endpointUrl;
	QUrl url(urlStr);
	if (!url.isValid()) {
		Q_EMIT checkFailed(tr("Invalid update endpoint URL."));
		return;
	}

	QNetworkRequest request(url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setHeader(QNetworkRequest::UserAgentHeader, QString("VulkanCapsViewer/%1").arg(currentVersion));

	checkReply = networkManager->get(request);
	connect(checkReply, &QNetworkReply::finished, this, &AppUpdater::onCheckReplyFinished);
}

void AppUpdater::onCheckReplyFinished()
{
	QNetworkReply* reply = checkReply;
	checkReply = nullptr;
	if (!reply) {
		return;
	}

	if (reply->error() != QNetworkReply::NoError) {
		const QString err = reply->errorString();
		reply->deleteLater();
		Q_EMIT checkFailed(err);
		return;
	}

	const QByteArray payload = reply->readAll();
	reply->deleteLater();

	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		Q_EMIT checkFailed(tr("Invalid update metadata received from server."));
		return;
	}

	QJsonObject root = doc.object();
	QJsonObject targetObj = root;

	// Support optional per-platform object if present
	const QString platformKey = currentPlatformKey();
	if (root.contains(platformKey) && root.value(platformKey).isObject()) {
		targetObj = root.value(platformKey).toObject();
	} else if (root.contains("platforms") && root.value("platforms").isObject()) {
		const QJsonObject platforms = root.value("platforms").toObject();
		if (platforms.contains(platformKey) && platforms.value(platformKey).isObject()) {
			targetObj = platforms.value(platformKey).toObject();
		}
	}

	QString remoteVersion = targetObj.value("version").toString();
	if (remoteVersion.isEmpty()) {
		remoteVersion = root.value("version").toString();
	}

	QString downloadUrl = targetObj.value("url").toString();
	if (downloadUrl.isEmpty()) {
		downloadUrl = targetObj.value("downloadUrl").toString();
	}
	if (downloadUrl.isEmpty()) {
		downloadUrl = targetObj.value("download_url").toString();
	}

	QString releaseNotes = targetObj.value("notes").toString();
	if (releaseNotes.isEmpty()) {
		releaseNotes = targetObj.value("releaseNotes").toString();
	}
	if (releaseNotes.isEmpty()) {
		releaseNotes = targetObj.value("changelog").toString();
	}
	if (releaseNotes.isEmpty()) {
		releaseNotes = root.value("notes").toString();
	}

	if (remoteVersion.isEmpty() || downloadUrl.isEmpty()) {
		Q_EMIT checkFailed(tr("Update metadata is missing version or download URL."));
		return;
	}

	if (isNewerVersion(currentAppVersion, remoteVersion)) {
		UpdateInfo info;
		info.currentVersion = currentAppVersion;
		info.latestVersion = remoteVersion;
		info.downloadUrl = downloadUrl;
		info.releaseNotes = releaseNotes;
		Q_EMIT updateAvailable(info);
	} else {
		Q_EMIT noUpdateAvailable();
	}
}

void AppUpdater::downloadUpdate(const UpdateInfo& info)
{
	cancelDownload();
	downloadCancelled = false;

	const QUrl url(info.downloadUrl);
	if (!url.isValid()) {
		Q_EMIT downloadFailed(tr("Invalid download URL: %1").arg(info.downloadUrl));
		return;
	}

	const QString baseTemp = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
	tempUpdateDir = QDir(baseTemp).filePath("VulkanCapsViewerUpdate");
	QDir dir(tempUpdateDir);
	if (dir.exists()) {
		dir.removeRecursively();
	}
	if (!dir.mkpath(".")) {
		Q_EMIT downloadFailed(tr("Could not create temporary update directory."));
		return;
	}

	QString fileName = QFileInfo(url.path()).fileName();
	if (fileName.isEmpty() || !fileName.endsWith(".zip", Qt::CaseInsensitive)) {
		fileName = QString("VulkanCapsViewer-%1.zip").arg(info.latestVersion);
	}
	zipFilePath = dir.filePath(fileName);

	downloadFile = new QFile(zipFilePath, this);
	if (!downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		const QString err = downloadFile->errorString();
		delete downloadFile;
		downloadFile = nullptr;
		Q_EMIT downloadFailed(tr("Could not open temporary file for writing: %1").arg(err));
		return;
	}

	QNetworkRequest request(url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setHeader(QNetworkRequest::UserAgentHeader, QString("VulkanCapsViewer/%1").arg(currentAppVersion));

	downloadReply = networkManager->get(request);
	connect(downloadReply, &QNetworkReply::readyRead, this, &AppUpdater::onDownloadReadyRead);
	connect(downloadReply, &QNetworkReply::downloadProgress, this, &AppUpdater::downloadProgress);
	connect(downloadReply, &QNetworkReply::finished, this, &AppUpdater::onDownloadFinished);
}

void AppUpdater::cancelDownload()
{
	downloadCancelled = true;
	if (downloadReply) {
		downloadReply->abort();
		downloadReply->deleteLater();
		downloadReply = nullptr;
	}
	if (downloadFile) {
		if (downloadFile->isOpen()) {
			downloadFile->close();
		}
		downloadFile->remove();
		delete downloadFile;
		downloadFile = nullptr;
	}
}

void AppUpdater::onDownloadReadyRead()
{
	if (downloadReply && downloadFile && downloadFile->isOpen()) {
		downloadFile->write(downloadReply->readAll());
	}
}

void AppUpdater::onDownloadFinished()
{
	QNetworkReply* reply = downloadReply;
	downloadReply = nullptr;

	if (!reply) {
		return;
	}

	if (downloadCancelled) {
		reply->deleteLater();
		return;
	}

	if (downloadFile && downloadFile->isOpen()) {
		downloadFile->write(reply->readAll());
		downloadFile->flush();
		downloadFile->close();
	}

	if (reply->error() != QNetworkReply::NoError) {
		const QString err = reply->errorString();
		reply->deleteLater();
		if (downloadFile) {
			downloadFile->remove();
			delete downloadFile;
			downloadFile = nullptr;
		}
		Q_EMIT downloadFailed(err);
		return;
	}

	reply->deleteLater();
	if (downloadFile) {
		delete downloadFile;
		downloadFile = nullptr;
	}

	Q_EMIT downloadFinished(zipFilePath);
}

QString AppUpdater::downloadedZipPath() const
{
	return zipFilePath;
}

bool AppUpdater::applyUpdateAndRestart(QString& errorMessage)
{
	if (zipFilePath.isEmpty() || !QFile::exists(zipFilePath)) {
		errorMessage = tr("Downloaded update archive was not found.");
		return false;
	}

	const QString appDir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
	const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
	const QString nativeZipPath = QDir::toNativeSeparators(zipFilePath);
	const QString nativeTempDir = QDir::toNativeSeparators(tempUpdateDir);
	const qint64 pid = QCoreApplication::applicationPid();

#if defined(Q_OS_WIN)
	const QString scriptPath = QDir(tempUpdateDir).filePath("apply_update.ps1");
	QFile scriptFile(scriptPath);
	if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		errorMessage = tr("Failed to create update helper script: %1").arg(scriptFile.errorString());
		return false;
	}

	auto escapePs = [](QString s) {
		return s.replace("'", "''");
	};

	QTextStream out(&scriptFile);
	out << "$ErrorActionPreference = 'Stop'\n";
	out << QString("$pidToWait = %1\n").arg(pid);
	out << QString("$zipPath = '%1'\n").arg(escapePs(nativeZipPath));
	out << QString("$appDir = '%1'\n").arg(escapePs(appDir));
	out << QString("$exePath = '%1'\n").arg(escapePs(exePath));
	out << QString("$tempDir = '%1'\n").arg(escapePs(nativeTempDir));
	out << "$extractDir = Join-Path $tempDir 'extracted'\n";
	out << "while (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) {\n";
	out << "    Start-Sleep -Milliseconds 250\n";
	out << "}\n";
	out << "Start-Sleep -Milliseconds 300\n";
	out << "try {\n";
	out << "    if (Test-Path $extractDir) { Remove-Item -Path $extractDir -Recurse -Force }\n";
	out << "    Expand-Archive -Path $zipPath -DestinationPath $extractDir -Force\n";
	out << "    $topDirs = Get-ChildItem -Path $extractDir -Directory\n";
	out << "    $topFiles = Get-ChildItem -Path $extractDir -File\n";
	out << "    if ($topDirs.Count -eq 1 -and $topFiles.Count -eq 0) {\n";
	out << "        $sourceDir = $topDirs[0].FullName\n";
	out << "    } else {\n";
	out << "        $sourceDir = $extractDir\n";
	out << "    }\n";
	out << "    Copy-Item -Path (Join-Path $sourceDir '*') -Destination $appDir -Recurse -Force\n";
	out << "    Start-Process -FilePath $exePath -WorkingDirectory $appDir\n";
	out << "} finally {\n";
	out << "    Remove-Item -Path $tempDir -Recurse -Force -ErrorAction SilentlyContinue\n";
	out << "}\n";
	scriptFile.close();

	const QStringList args = {
		"-NoProfile",
		"-ExecutionPolicy", "Bypass",
		"-WindowStyle", "Hidden",
		"-File", QDir::toNativeSeparators(scriptPath)
	};
	if (!QProcess::startDetached("powershell.exe", args)) {
		errorMessage = tr("Failed to launch updater helper process.");
		return false;
	}

	QApplication::quit();
	return true;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
	const QString scriptPath = QDir(tempUpdateDir).filePath("apply_update.sh");
	QFile scriptFile(scriptPath);
	if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		errorMessage = tr("Failed to create update helper script: %1").arg(scriptFile.errorString());
		return false;
	}

	auto escapeSh = [](QString s) {
		return s.replace("'", "'\\''");
	};

	QTextStream out(&scriptFile);
	out << "#!/bin/sh\n";
	out << QString("PID_TO_WAIT=%1\n").arg(pid);
	out << QString("ZIP_PATH='%1'\n").arg(escapeSh(nativeZipPath));
	out << QString("APP_DIR='%1'\n").arg(escapeSh(appDir));
	out << QString("EXE_PATH='%1'\n").arg(escapeSh(exePath));
	out << QString("TEMP_DIR='%1'\n").arg(escapeSh(nativeTempDir));
	out << "EXTRACT_DIR=\"$TEMP_DIR/extracted\"\n";
	out << "while kill -0 \"$PID_TO_WAIT\" 2>/dev/null; do sleep 0.25; done\n";
	out << "rm -rf \"$EXTRACT_DIR\" && mkdir -p \"$EXTRACT_DIR\"\n";
	out << "unzip -o \"$ZIP_PATH\" -d \"$EXTRACT_DIR\"\n";
	out << "cp -rf \"$EXTRACT_DIR\"/* \"$APP_DIR\"/\n";
	out << "chmod +x \"$EXE_PATH\"\n";
	out << "nohup \"$EXE_PATH\" >/dev/null 2>&1 &\n";
	out << "rm -rf \"$TEMP_DIR\"\n";
	scriptFile.close();
	scriptFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

	if (!QProcess::startDetached("/bin/sh", { scriptPath })) {
		errorMessage = tr("Failed to launch updater helper process.");
		return false;
	}

	QApplication::quit();
	return true;
#else
	errorMessage = tr("Automatic self-update is not supported on this platform.");
	return false;
#endif
}
