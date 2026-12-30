#pragma once

// Host side of the System service: implements src/app/settings/SystemService.h on top of the Classic objects. It adds no
// behavior: every method is the call Classic makes (src/legacy/SettingsScreen.cpp buildRows() System rows, facts(), the Wi-Fi flow;
// src/host/App.cpp rebootMister()/startMisterCore()/startAssetDownload()/the backup report).
//   Needs: Context: preferences (clock, time zone, screensaver), discDrive, discCores, discInstaller, library, favorites,
//   images, theme; Context::settingsHost: backup hooks, rebootMister, startAssetDownload/assetDownloadStatus/...,
//   startMisterCore, framebufferInfo; owns a Wifi and a SystemInfo (as SettingsScreen does).

#include <chrono>
#include <memory>

#include "Storage.h"
#include "KioskLock.h"
#include "Preferences.h"
#include "SystemInfo.h"
#include "Wifi.h"
#include "api/ApiControl.h"
#include "app/settings/SystemService.h"
#include "bridge/settings/AdapterEnv.h"
#include "bridge/settings/BiosReportAdapter.h"
#include "db/Cache.h"

class AppSystemSettings : public patsgui::SystemService {
public:
    explicit AppSystemSettings(const AdapterEnv &env);

    bool available() const override;
    void update(float deltaSeconds) override;
    patsgui::DiscDriveInfo disc() const override;
    patsgui::DiscInstallInfo discInstall() const override;
    bool startDiscInstall() override;
    void cancelDiscInstall() override;
    std::vector<patsgui::SystemFact> facts() const override;
    bool use24HourClock() const override;
    void setUse24HourClock(bool on) override;
    bool databaseBackupToUsb() const override { return env_.context.preferences.backupToUsb(); }
    void setDatabaseBackupToUsb(bool on) override { env_.context.preferences.setBackupToUsb(on); }
    bool databaseInUse() const override { return storage::useSqlite(); }
    bool clearCache() override { return db::cache::clearAll(); }
    std::string timeZone() const override;
    bool setTimeZone(const std::string &zone) override;
    std::vector<std::string> timeZoneRegions() const override;
    std::vector<std::string> timeZonesIn(const std::string &region) const override;
    int screensaverDelay() const override;
    void setScreensaverDelay(int seconds) override;
    std::string screensaverStyle() const override;
    void setScreensaverStyle(const std::string &style) override;
    std::string attractSource() const override;
    void setAttractSource(const std::string &source) override;
    int attractGameMinutes() const override;
    void setAttractGameMinutes(int minutes) override;
    std::vector<AttractPlaylist> attractPlaylists() const override;
    std::vector<std::string> attractSystems() const override;
    patsgui::ApiInfo api() const override;
    bool setApiEnabled(bool on, std::string &error) override;
    void setApiAllowControl(bool on) override;
    void setApiAllowManageGames(bool on) override;
    void setApiMcp(bool on) override;
    bool setApiPort(int port, std::string &error) override;
    patsgui::BiosReport biosReport() const override;
    void biosCheckNow() override;
    bool kioskEnabled() const override;
    bool kioskCheckPin(const std::string &pin) const override;
    bool kioskEnable(const std::string &pin) override;
    bool kioskDisable() override;
    bool startBackup() override;
    patsgui::BackupInfo backup() const override;
    void acknowledgeBackup() override;
    patsgui::IconDownloadInfo icons() const override;
    patsgui::IconStart startIconDownload() override;
    bool wifiAvailable() const override;
    bool wifiStartScan(std::string &error) override;
    bool wifiScanComplete() const override;
    std::vector<patsgui::WifiNetwork> wifiScanResults(std::string &error) override;
    bool wifiBeginTest(const std::string &ssid, const std::string &password, bool open, bool hidden,
                       std::string &error) override;
    patsgui::WifiTest wifiPollTest(float deltaSeconds) override;
    bool wifiTesting() const override;
    bool wifiNeedsCountryCode() const override;
    bool wifiSetCountryCode(const std::string &country, std::string &error) override;
    bool wifiSaveTestedNetwork(std::string &error) override;
    void wifiRollback() override;
    void returnToMisterMenu() override;
    bool reboot(std::string &error) override;

private:
    void redrawShell() const { if (env_.invalidate) env_.invalidate(); }

    AdapterEnv env_;
    Wifi wifi_;           // SettingsScreen::wifi_
    SystemInfo info_;     // SettingsScreen::system_
    api::ApiControl apiControl_;   // the API service (docs/API.md): api.txt, its state file, the process
    mutable patsgui::ApiInfo apiCache_;   // read again at most once a second (the Settings tab asks every frame)
    mutable std::chrono::steady_clock::time_point apiAt_;
    mutable bool apiRead_ = false;
    mutable KioskLock kiosk_;   // the PIN file (docs/KIOSK.md); read again at most every two seconds
};
