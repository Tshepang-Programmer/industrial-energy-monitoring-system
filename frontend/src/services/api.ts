// frontend/src/services/api.ts

// FastAPI backend running on your laptop.
const API_BASE_URL = 'http://192.168.0.192:8000/api';

// ============================================================
// TYPES
// ============================================================

export interface SensorReading {
  id: number;
  device_id: number;
  voltage: number | null;
  current: number | null;
  power: number | null;
  energy: number | null;
  power_factor: number | null;
  frequency: number | null;
  temperature: number | null;
  humidity: number | null;
  pressure: number | null;
  vibration: number | null;
  timestamp: string;
}

export interface Device {
  id: number;
  device_id: string;
  device_name: string;
  device_type: string;
  location: string;
  status: string;
  created_at: string;
}

export interface DeviceDetails extends Device {
  latest_reading: SensorReading | null;
}

export interface PaginatedReadingsResponse {
  total_count: number;
  limit: number;
  offset: number;
  readings: SensorReading[];
}

// ============================================================
// API RESPONSE HANDLING
// ============================================================

async function fetchJSON<T>(url: string): Promise<T> {
  const response = await fetch(url);

  if (!response.ok) {
    throw new Error(
      `API request failed (${response.status} ${response.statusText})`,
    );
  }

  return response.json() as Promise<T>;
}

// ============================================================
// DEVICES
// ============================================================

// Retrieve all registered devices.
export async function getDevices(): Promise<Device[]> {
  return fetchJSON<Device[]>(`${API_BASE_URL}/devices/`);
}

// Retrieve one device and its latest stored reading.
export async function getDeviceDetails(
  deviceId: number,
): Promise<DeviceDetails> {
  return fetchJSON<DeviceDetails>(
    `${API_BASE_URL}/devices/${deviceId}`,
  );
}

// ============================================================
// SENSOR READINGS
// ============================================================

// Retrieve paginated sensor readings for a device.
export async function getSensorReadings(
  deviceId: number,
  limit = 10,
  offset = 0,
): Promise<PaginatedReadingsResponse> {
  const params = new URLSearchParams({
    limit: String(limit),
    offset: String(offset),
  });

  return fetchJSON<PaginatedReadingsResponse>(
    `${API_BASE_URL}/readings/${deviceId}?${params.toString()}`,
  );
}

// Retrieve the most recent sensor reading.
export async function getLatestReading(
  deviceId: number,
): Promise<SensorReading | null> {
  const result = await getSensorReadings(deviceId, 1, 0);

  return result.readings.length > 0
    ? result.readings[0]
    : null;
}