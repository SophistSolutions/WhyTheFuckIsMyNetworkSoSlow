import { OperatingSystem } from '../models/OperatingSystem';

export interface IComponent {
  URL?: string;
  name: string;
  version: string;
}
export interface ICurrentMachine {
  device?: string; // its device's ID (GET /api/v1/devices/{id}) - none until WTF's database has loaded
  operatingSystem: OperatingSystem;
  machineUptime?: string;
  runQLength?: number;
  totalCPUUsage?: number;
}
interface ICommonStatistics {
  min?: string;
  max?: string;
  mean?: string;
  median?: string;
  stddev?: string;
}
export interface IAPIEndpoint {
  callsCompleted: number;
  errors: number;
  callTimes?: ICommonStatistics;
  medianRunningAPITasks?: number;
}
export interface IWebServerStats {
  threadPool: {threads: number, tasksStillQueued: number, averageTaskRunTime?: string;}
  connections: {open: number; active: number; openConnectionsLifetime: ICommonStatistics, openConnectionsRequests: ICommonStatistics, activeConnectionsRequests: ICommonStatistics, piningForTheFjords: number}
}
export interface IDatabase {
  errors?: number;
  fileSize?: number;
  readDurationStats?: ICommonStatistics;
  writeDurationStats?: ICommonStatistics;
  reads?: number;
  writes?: number;
}
export interface ICurrentProcess {
  averageCPUTimeUsed?: number;
  combinedIOReadRate?: number;
  combinedIOWriteRate?: number;
  processUptime?: string;
  workingOrResidentSetSize?: number;
}
export interface IServerInfo {
  debugBuild?: boolean; // a Debug build of the backend - slower than a Release build (absent before WTF 1.0d22)
  apiEndpoint?: IAPIEndpoint;
  webServer?:IWebServerStats;
  componentVersions: IComponent[];
  currentMachine: ICurrentMachine;
  currentProcess: ICurrentProcess;
  database: IDatabase;
}
export interface IAbout {
  applicationVersion: string;
  serverInfo: IServerInfo;
}
