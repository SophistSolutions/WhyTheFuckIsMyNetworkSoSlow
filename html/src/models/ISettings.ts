/**
 *  What to measure, and how often (Model.h's Settings::Measurements)
 */
export interface IMeasurementSettings {
  gateways: boolean;
  internet: boolean;
  publicHosts: string[];
  intervalMinutes: number;
  probesPerBurst: number;
  probeSpacingSeconds: number;
  probeTimeoutSeconds: number;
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
