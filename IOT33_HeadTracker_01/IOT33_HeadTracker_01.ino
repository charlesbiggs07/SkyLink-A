#include <Arduino_LSM6DS3.h>

// ---------- USER CONFIG ----------
// Recenter button (connect to GND when pressed)
const int BTN_CENTER = 2;

// Complementary filter constant (0–1).
// Higher = trust gyro more; lower = trust accel more.
const float ALPHA = 0.98;

// Clamp ranges (degrees)
const float YAW_MAX   =  90.0f;
const float YAW_MIN   = -90.0f;
const float PITCH_MAX =  45.0f;
const float PITCH_MIN = -45.0f;
// ---------------------------------

// State variables
float yaw_deg   = 0.0f;  // left/right
float pitch_deg = 0.0f;  // up/down

// Center (zero) offsets
float yaw_center   = 0.0f;
float pitch_center = 0.0f;

// For timekeeping
unsigned long lastMillis = 0;

// Helper: recenter current orientation to 0,0
void recenter()
{
  yaw_center   = yaw_deg;
  pitch_center = pitch_deg;
}

void setup()
{
  Serial.begin(115200);
  while (!Serial) {
    ; // wait for USB serial
  }

  pinMode(BTN_CENTER, INPUT_PULLUP);  // button to GND = pressed

  if (!IMU.begin()) {
    Serial.println("Failed to initialize IMU!");
    while (1) {
      delay(1000);
    }
  }

  Serial.println("Nano 33 IoT Head Tracker started.");
  lastMillis = millis();

  // Give IMU a moment to settle
  delay(200);
  recenter();
}

void loop()
{
  // Compute dt (seconds)
  unsigned long nowMillis = millis();
  float dt = (nowMillis - lastMillis) / 1000.0f;
  if (dt <= 0.0f) {
    dt = 0.001f;
  }
  lastMillis = nowMillis;

  float ax, ay, az;
  float gx, gy, gz;

  // Read IMU; if data not ready, just skip this loop iteration
  if (!IMU.readAcceleration(ax, ay, az)) {
    return;
  }
  if (!IMU.readGyroscope(gx, gy, gz)) {
    return;
  }

  // LSM6DS3 gives:
  //  accel in g's
  //  gyro in dps (degrees per second)

  // ---- Compute pitch from accelerometer ----
  // This is a standard approximation; you may tweak axes if needed
  float pitch_acc = atan2(-ax, sqrt(ay * ay + az * az)) * 180.0f / PI;

  // ---- Integrate gyro for yaw/pitch ----
  // Assuming gz = yaw rate (turning head left/right)
  // and gy = pitch rate (nodding up/down).
  float yaw_gyro_delta   = gz * dt;  // deg
  float pitch_gyro_delta = gy * dt;  // deg

  yaw_deg   += yaw_gyro_delta;
  pitch_deg += pitch_gyro_delta;

  // ---- Complementary filter for pitch ----
  pitch_deg = ALPHA * (pitch_deg) + (1.0f - ALPHA) * pitch_acc;

  // ---- Handle recenter button ----
  if (digitalRead(BTN_CENTER) == LOW) {
    recenter();
  }

  // Apply center offsets
  float yaw_out   = yaw_deg   - yaw_center;
  float pitch_out = pitch_deg - pitch_center;

  // Clamp to desired ranges
  if (yaw_out   > YAW_MAX)   yaw_out   = YAW_MAX;
  if (yaw_out   < YAW_MIN)   yaw_out   = YAW_MIN;
  if (pitch_out > PITCH_MAX) pitch_out = PITCH_MAX;
  if (pitch_out < PITCH_MIN) pitch_out = PITCH_MIN;

  // ---- OUTPUT: THIS IS WHAT THE RADXA EXPECTS ----
  // Single CSV line: yaw,pitch
  // e.g. "12.3,-4.7"
  Serial.print(yaw_out, 1);
  Serial.print(",");
  Serial.println(pitch_out, 1);

  // Small delay to keep output at a sane rate (e.g. ~100 Hz max)
  // You can tweak or remove this later if needed.
  delay(5);
}
