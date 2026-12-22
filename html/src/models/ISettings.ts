/**
 *  What to measure, and how often (Model.h's Settings::Measurements)
 */
export interface IMeasurementSettings {
  gateways: boolean;
  isp: boolean;
  internet: boolean;
  dns: boolean; // time DNS lookups
  wifi: boolean;
  traffic: boolean;
  watchedDevices: boolean; // probe the devices watched (each device's own setting), at the addresses each has now
  publicHosts: string[];
  intervalMinutes: number;
  probesPerBurst: number;
  probeSpacingSeconds: number;
  probeTimeoutSeconds: number;
  sampleSeconds: number; // how often Wi-Fi and traffic are read
}

/**
 *  The settings kept in the database - GET and PUT /api/v1/settings (Model.h's Settings)
 */
export interface ISettings {
  measurements: IMeasurementSettings;
}

/**
 *  This instance's settings, from AppSettings.json - GET /api/v1/settings/instance, read-only (Model.h's
 *  InstanceSettings)
 */
export interface IInstanceSettings {
  settingsFile: string;
  dataDirectory: string;
  webServerPort: number;
  database: {
    kind: 'SQLite' | 'JSON-File' | 'JSON-Directory';
    path: string;
  };
  backupFile?: string;
  logging: {
    toSystemLog: boolean;
    toStdOut: boolean;
  };
}
