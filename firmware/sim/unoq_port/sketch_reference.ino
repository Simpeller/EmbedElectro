#include <Arduino_RouterBridge.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include "AdaptivePredictor.h"
#include "PredictionAlgorithms.h"
#include <Servo.h>
#include <SimpleKalmanFilter.h>
#include <RunningMedian.h>

// UNO Q Zephyr exposes RGB channels without the legacy `_PIN` suffix.
#ifndef LED3_R_PIN
#define LED3_R_PIN LED3_R
#define LED3_G_PIN LED3_G
#define LED3_B_PIN LED3_B
#define LED4_R_PIN LED4_R
#define LED4_G_PIN LED4_G
#define LED4_B_PIN LED4_B
#endif

#include "LEDEngine.h"

// Provide missing AdaptivePredictor::min implementation to fix linker error
int AdaptivePredictor::min(int a, int b) const {
    return (a < b) ? a : b;
}

// Sensor Pins (Analog) - Only A0 through A5 are available on Uno Q
const int FLOW_SENSOR_PIN = A0;
const int TEMP_SENSOR_PIN = A1;
const int COND_SENSOR_PIN = A2;
const int TURB_SENSOR_PIN = A3;
const int LEVEL_SENSOR_PIN = A4;
const int FLOAT_SWITCH_PIN = A5;

// Actuator Pins (Digital)
const int MOTOR1_PIN = 4;
const int MOTOR2_PIN = 7;
const int MOTOR3_PIN = 8;
const int SOLENOID1_PIN = 12;
const int SOLENOID2_PIN = 13;   // also built-in LED
const int SERVO_PIN = 9;



// SIMPELLER MCU CONNECTIVITY PATCH START
const char MCU_SERIAL_NUMBER[] = "4164187657";
const char FIRMWARE_VERSION[] = "2.3.14";
const char FIRMWARE_BUILD[] = "Simpeller-2.3.14-layered-router-watchdog-20261029";
String wifiPairingStatus = "IDLE";
String wifiSsidLabel = "";
unsigned long lastConnectivityPublish = 0;
unsigned long routerHeartbeatCounter = 0;
unsigned long sequenceCheckStartedAt = 0;
bool sequenceCheckRunning = false;
unsigned long servoLedPulseUntil = 0;
unsigned long relayLedPulseUntil = 0;
uint8_t relayLedRed = 0;
uint8_t relayLedGreen = 0;
uint8_t relayLedBlue = 0;

// Deterministic hardening only: ML remains observational until it has
// representative, independently labelled Simpeller data.
constexpr unsigned long MCU_RESTART_INTERVAL_MS = 24UL * 60UL * 60UL * 1000UL;

struct WaterQualityDiagnostics {
    float anomalyScore = 0.0f;
    float turbidityZ = 0.0f;
    float conductivityZ = 0.0f;
    float temperatureZ = 0.0f;
    float flowZ = 0.0f;
    uint8_t validityMask = 0;
    bool baselineReady = false;
};

struct AdaptiveBaseline {
    float mean = 0.0f;
    float variance = 1.0f;
    unsigned long samples = 0;
};

WaterQualityDiagnostics waterQualityDiagnostics;
AdaptiveBaseline qualityBaselines[4]; // turbidity, conductivity, temperature, flow

struct GreywaterProcessState {
    float conductivity_c25 = 0.0;
    float tds_estimated = 0.0;
    float turbidity_predicted = 0.0;
    float conductivity_slope_per_min = 0.0;
    bool sensor_stream_stale = true;
    bool quality_ok = false;
    String quality_band = "unknown";
    String action = "BOOT";
    unsigned long last_sensor_payload_ms = 0;
    unsigned long last_process_publish_ms = 0;
    unsigned long last_heartbeat_ms = 0;
    bool heartbeat_on = false;
};

GreywaterProcessState processState;
// SIMPELLER MCU CONNECTIVITY PATCH END

// ==================== PIN CONFIGURATION WITH PINENTRY STRUCTURE ====================
struct PinEntry { 
    const char* name; 
    uint8_t pin; 
    bool activeLow; 
    bool logicalState;
    const char* type;
    const char* description;
};

// Main pin configuration
static const PinEntry kPins[] = {
    // RGB LED 3
    {"LED3_R", LED3_R_PIN, false, false, "RGB", "RGB LED 3 Red - Servo/Motor1"},
    {"LED3_G", LED3_G_PIN, false, false, "RGB", "RGB LED 3 Green - Servo/Motor1"},
    {"LED3_B", LED3_B_PIN, false, false, "RGB", "RGB LED 3 Blue - Servo/Motor1"},
    
    // RGB LED 4
    {"LED4_R", LED4_R_PIN, false, false, "RGB", "RGB LED 4 Red - Motor2/Motor3"},
    {"LED4_G", LED4_G_PIN, false, false, "RGB", "RGB LED 4 Green - Motor2/Motor3"},
    {"LED4_B", LED4_B_PIN, false, false, "RGB", "RGB LED 4 Blue - Motor2/Motor3"},
    
    // Motors & Relays
    {"MOTOR1", MOTOR1_PIN, false, false, "MOTOR", "Main Circulation Motor"},
    {"MOTOR2", MOTOR2_PIN, false, false, "MOTOR", "Secondary Filtration Motor"},
    {"MOTOR3", MOTOR3_PIN, false, false, "MOTOR", "Emergency Backup Motor"},
    
    // Solenoids
    {"SOLENOID1", SOLENOID1_PIN, false, false, "SOLENOID", "Chemical Dosing Solenoid"},
    {"SOLENOID2", SOLENOID2_PIN, false, false, "SOLENOID", "Fresh Water Inlet Solenoid"},
    
    // Servo
    {"SERVO", SERVO_PIN, false, false, "SERVO", "Flow Control Servo Valve"},
    
    // Built-in LED
    {"LED_BUILTIN", LED_BUILTIN, false, false, "LED", "System Status LED"},
    
    // Sensor Pins
    {"FLOW_SENSOR", FLOW_SENSOR_PIN, false, false, "SENSOR", "Flow sensor"},
    {"TEMP_SENSOR", TEMP_SENSOR_PIN, false, false, "SENSOR", "Temperature sensor"},
    {"COND_SENSOR", COND_SENSOR_PIN, false, false, "SENSOR", "Conductivity sensor"},
    {"TURB_SENSOR", TURB_SENSOR_PIN, false, false, "SENSOR", "Turbidity sensor"},
    {"LEVEL_SENSOR", LEVEL_SENSOR_PIN, false, false, "SENSOR", "Water level sensor"},
    {"FLOAT_SWITCH", FLOAT_SWITCH_PIN, false, false, "SENSOR", "Float switch"}
};

static const int PIN_COUNT = sizeof(kPins) / sizeof(kPins[0]);

// Helper functions
static inline int findPinIndex(const char* name) {
    for (int i = 0; i < PIN_COUNT; ++i) {
        if (strcmp(kPins[i].name, name) == 0) return i;
    }
    return -1;
}

static inline int findPinIndexByPin(uint8_t pin) {
    for (int i = 0; i < PIN_COUNT; ++i) {
        if (kPins[i].pin == pin) return i;
    }
    return -1;
}

// ==================== SYSTEM MODES AND STATES ====================
enum ControlMode { MANUAL, AUTOMATIC, SEMI_AUTO, MAINTENANCE };
enum SystemState { NORMAL, HIGH_FLOW, LOW_QUALITY, EMERGENCY, WARNING, CALIBRATION };
enum SequenceState { SEQ_IDLE, SEQ_SERVO_ACTIVE, SEQ_MOTOR1_ACTIVE, SEQ_MOTOR2_ACTIVE, SEQ_MOTOR3_ACTIVE, SEQ_CLEANING_ACTIVE };
enum SystemPriority {
    PRIORITY_EMERGENCY = 0,
    PRIORITY_MANUAL_OVERRIDE = 1,
    PRIORITY_ACTIVE_SEQUENCE = 2,
    PRIORITY_SENSOR_TRIGGERS = 3,
    PRIORITY_PROGRESSIVE_CYCLE = 4,
    PRIORITY_ROUTINE_CONTROLS = 5
};
enum SensorProfile { SENSOR_PROFILE_NONE, SENSOR_PROFILE_CONNECTED };

// ==================== PROGRESSIVE CYCLE SYSTEM ====================
enum CycleState {
    CYCLE_INITIAL,
    CYCLE_LOW_FLOW,
    CYCLE_MEDIUM_FLOW, 
    CYCLE_HIGH_FLOW,
    CYCLE_MAINTENANCE,
    CYCLE_CALIBRATION
};

struct ProgressiveCycle {
    CycleState currentCycle = CYCLE_INITIAL;
    unsigned long cycleStartTime = 0;
    unsigned long cycleIntervals[6] = {30000, 60000, 120000, 240000, 180000, 60000}; 
    float volumeThresholds[6] = {250.0, 500.0, 750.0, 1000.0, 0.0, 0.0};
    int currentCycleIndex = 0;
    bool autoAdvance = true;
    unsigned long nextTriggerTime = 0;
    int cycleIterations = 0;
    float efficiencyScore = 0.0;
};

// ==================== COMPREHENSIVE SYSTEM STRUCTURES ====================
struct SensorState {
    float value;
    float minValue;
    float maxValue;
    float averageValue;
    unsigned long lastPublishTime;
    unsigned long lastReadTime;
    float changeRate;
    bool hasInitialReading;
    bool isCalibrated;
    float calibrationOffset;
};

struct SensorData {
    float flow_rate = 0.0;
    float temperature = 0.0;
    float conductivity = 0.0;
    float turbidity = 0.0;
    float tds = 0.0;
    int water_level = 0;
    float flow_volume = 0.0;
    float ph_level = 7.0;
    float oxygen_level = 8.0;
    unsigned long timestamp = 0;
    float quality_score = 0.0;
};

struct SystemStatus {
    ControlMode system_mode = AUTOMATIC;
    SystemState system_state = NORMAL;
    SequenceState sequence_state = SEQ_IDLE;
    SystemPriority current_priority = PRIORITY_ROUTINE_CONTROLS;
    
    bool emergency_state = false;
    bool sequence_active = false;
    bool sequence_paused = false;
    unsigned long sequence_start_time = 0;
    unsigned long sequence_pause_time = 0;
    
    bool motor1_running = false;
    bool motor2_running = false;
    bool motor3_running = false;
    bool solenoid1_status = false;
    bool solenoid2_status = false;
    bool servo_state = false;
    int servo_angle = 0;
    int sequence_count = 0;
    int cleaning_sequence_count = 0;

    bool motor1_manual_override = false;
    bool motor2_manual_override = false;
    bool motor3_manual_override = false;
    bool solenoid1_manual_override = false;
    bool solenoid2_manual_override = false;
    bool servo_manual_override = false;
    
    unsigned long loop_time_ms = 0;
    unsigned long uptime = 0;
    int error_count = 0;
    String last_error = "";
    float system_efficiency = 0.0;
};

struct SystemEvent {
    char message[120];
    unsigned long timestamp;
    int eventType;
    String source;
};

// Enhanced Turbidity Predictor
struct TurbidityPredictor {
    SimpleKalmanFilter kalmanFilter = SimpleKalmanFilter(2, 2, 0.1);
    RunningMedian turbidityBuffer = RunningMedian(20);
    
    float predictedTurbidity = 0.0;
    float trendSlope = 0.0;
    float confidence = 0.0;
    unsigned long lastPredictionTime = 0;
    
    float movingAverage = 0.0;
    float variance = 0.0;
    int sampleCount = 0;
    
    void update(float currentTurbidity, unsigned long currentTime) {
        turbidityBuffer.add(currentTurbidity);
        predictedTurbidity = kalmanFilter.updateEstimate(currentTurbidity);
        
        if (sampleCount > 0) {
            unsigned long timeDelta = currentTime - lastPredictionTime;
            if (timeDelta > 0) {
                trendSlope = (currentTurbidity - movingAverage) / (timeDelta / 1000.0);
            }
        }
        
        updateStatistics(currentTurbidity);
        calculateConfidence();
        
        lastPredictionTime = currentTime;
        sampleCount++;
    }
    
    void updateStatistics(float newValue) {
        if (sampleCount == 0) {
            movingAverage = newValue;
            variance = 0.0;
        } else {
            float oldAverage = movingAverage;
            movingAverage = oldAverage + (newValue - oldAverage) / (sampleCount + 1);
            variance = variance + ((newValue - oldAverage) * (newValue - movingAverage) - variance) / (sampleCount + 1);
        }
    }
    
    void calculateConfidence() {
        if (variance == 0 || sampleCount < 5) {
            confidence = 0.0;
            return;
        }
        float stdDev = sqrt(variance);
        float relativeStdDev = stdDev / movingAverage;
        confidence = constrain(1.0 - (relativeStdDev * 2.0), 0.0, 1.0);
        if (sampleCount > 20) {
            confidence = constrain(confidence + 0.1, 0.0, 1.0);
        }
    }
    
    float getNextPrediction(unsigned long timeAheadMs = 5000) {
        float timeFactor = timeAheadMs / 1000.0;
        return predictedTurbidity + (trendSlope * timeFactor);
    }
    
    float getMedian() {
        return turbidityBuffer.getMedian();
    }
    
    bool isRisingTrend(float threshold = 0.1) {
        return trendSlope > threshold;
    }
    
    bool isFallingTrend(float threshold = -0.1) {
        return trendSlope < threshold;
    }
    
    void reset() {
        turbidityBuffer.clear();
        sampleCount = 0;
        movingAverage = 0.0;
        variance = 0.0;
        confidence = 0.0;
    }
};

// Data Processing Structure
struct DataProcessor {
    struct SensorWindow {
        float values[30];
        int index = 0;
        int count = 0;
        unsigned long lastUpdate = 0;
        
        void add(float value) {
            values[index] = value;
            index = (index + 1) % 30;
            if (count < 30) count++;
            lastUpdate = millis();
        }
        
        float getAverage() {
            if (count == 0) return 0.0;
            float sum = 0.0;
            for (int i = 0; i < count; i++) sum += values[i];
            return sum / count;
        }
        
        float getStdDev() {
            if (count < 2) return 0.0;
            float avg = getAverage();
            float variance = 0.0;
            for (int i = 0; i < count; i++) variance += pow(values[i] - avg, 2);
            variance /= (count - 1);
            return sqrt(variance);
        }
    };
    
    SensorWindow turbidityWindow;
    SensorWindow flowWindow;
    
    struct PredictionResult {
        float value;
        float confidence;
        float trend;
        bool isStable;
        bool isRising;
        float predictedIn5s;
    };
    
    PredictionResult analyzeTurbidity(float currentTurbidity) {
        turbidityWindow.add(currentTurbidity);
        PredictionResult result;
        result.value = currentTurbidity;
        result.trend = calculateTrend(turbidityWindow);
        result.isStable = isStableReading(turbidityWindow);
        result.isRising = result.trend > 0.5;
        result.predictedIn5s = currentTurbidity + (result.trend * 5.0);
        float stabilityScore = result.isStable ? 1.0 : 0.5;
        float trendScore = 1.0 - fabs(result.trend) / 10.0;
        result.confidence = (stabilityScore + trendScore) / 2.0;
        return result;
    }
    
private:
    float calculateTrend(SensorWindow& window) {
        if (window.count < 5) return 0.0;
        float sumX = 0.0, sumY = 0.0, sumXY = 0.0, sumX2 = 0.0;
        int n = min(window.count, 10);
        for (int i = 0; i < n; i++) {
            int idx = (window.index - i - 1 + 30) % 30;
            sumX += i;
            sumY += window.values[idx];
            sumXY += i * window.values[idx];
            sumX2 += i * i;
        }
        float slope = (n * sumXY - sumX * sumY) / (n * sumX2 - sumX * sumX);
        return slope * 10.0;
    }
    
    bool isStableReading(SensorWindow& window) {
        if (window.count < 5) return false;
        return window.getStdDev() < 2.0;
    }
};

// ==================== EVENT AND SCHEDULING STRUCTURES ====================
struct ScheduledAction {
    unsigned long scheduledTime;
    String actionType;
    String reason;
    float predictedValue;
    float threshold;
    bool executed;
};

#define EVENT_HISTORY_SIZE 50
SystemEvent eventHistory[EVENT_HISTORY_SIZE];
int eventIndex = 0;

ScheduledAction scheduledActions[5];
int scheduledActionCount = 0;

// ==================== GLOBAL PREDICTIVE SYSTEMS ====================
struct PredictiveControlParams {
    float turbidityWarningThreshold = 30.0;
    float turbidityCriticalThreshold = 50.0;
    float predictedSafetyMargin = 5.0;
    float flowRateInfluence = 0.5;
    int predictionHorizon = 10;
    float confidenceThreshold = 0.7;
    float servoKp = 0.5;
    float servoKi = 0.1;
    float servoKd = 0.2;
    float integralTerm = 0.0;
    float previousError = 0.0;
};

PredictiveControlParams predictiveControl;  // single definition

// ==================== GLOBAL VARIABLES ====================
// Global counters for sequence re-triggering (so they can be reset externally)
int g_consecutivePoorReadings = 0;
int g_consecutivePoorPredictions = 0;

TurbidityPredictor turbidityPredictor;
DataProcessor dataProcessor;
AdaptivePredictor flowPredictor;
SensorData sensorData;
SystemStatus systemStatus;
ProgressiveCycle progressiveCycle;
SensorProfile sensorProfile = SENSOR_PROFILE_NONE;
Servo waterServo;

SensorState flowState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};
SensorState tempState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};
SensorState condState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};
SensorState turbState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};
SensorState levelState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};
SensorState tdsState = {0, 0, 0, 0, 0, 0, 0, false, false, 0};

// Timing variables
unsigned long lastSensorReadTime = 0;
unsigned long lastPublishTime = 0;
unsigned long lastFlowCalcTime = 0;
unsigned long lastTrendUpdate = 0;
unsigned long lastEfficiencyCalc = 0;
unsigned long motor1StartTime = 0;
unsigned long motor2StartTime = 0;
unsigned long motor3StartTime = 0;
unsigned long sequenceStartTime = 0;
bool alpineContinuousMonitoring = true;
bool alpineStandbyOutputsSafe = false;
bool floatTankLow = false;
float sequenceTargetVolumeLitres = 0.0f;
float sequenceStartVolumeLitres = 0.0f;
unsigned long sequencePhaseStartedAt = 0;
uint8_t incomingFlowSamples = 0;
unsigned long noFlowSince = 0;
unsigned long lastFlowDecisionTimestamp = 0;
bool incomingMonitoringAnnounced = false;
bool idleRelayProofActive = false;
uint8_t idleRelayProofStep = 0;
unsigned long idleRelayProofStepStartedAt = 0;
unsigned long lastIdleRelayProofAt = 0;
bool continuousMonitorServoOpen = false;
unsigned long continuousMonitorServoChangedAt = 0;
unsigned long lastServoActionTime = 0;
unsigned long lastMaintenanceCheck = 0;

// Flow sensor
volatile unsigned long pulseCount = 0;
float flowVolumeMotor1 = 0.0;
float flowVolumeMotor2 = 0.0;
float accumulatedFlowVolume = 0.0;

// Cleaning sequence
unsigned long lastFlowTime = 0;
unsigned long cleaningStartTime = 0;
bool cleaningInProgress = false;
bool commissioningActive = false;
bool bootSelfStartPending = true;
bool bootSelfTestComplete = false;
bool manualEmergencyLatched = false;
volatile bool bridgeCommandPending = false;
char pendingBridgeCommand[384] = {0};
bool bridgeReady = false;
String activeDppTag = "";
String dppSerialBuffer = "";
unsigned long lastDppTagAt = 0;
float dppCycleStartVolume = 0.0f;
bool dppCycleTracking = false;
constexpr unsigned long DPP_TAG_DEBOUNCE_MS = 1500;
unsigned long lastBridgeInitAttempt = 0;
uint8_t commissioningStep = 0;
unsigned long commissioningStepStarted = 0;
int cleaningSequenceCount = 0;
int currentServoAngle = 0;

// Pin logical states
bool pinLogicalStates[PIN_COUNT] = {false};

// ==================== CONSTANTS AND CONFIGURATION ====================
#define MIN_LOOP_TIME_MS 10
#define MAX_LOOP_TIME_MS 1000
#define CRITICAL_LOOP_TIME_MS 500
#define STATUS_PUBLISH_INTERVAL 2000
#define PING_INTERVAL 5000
#define SENSOR_TIMEOUT_MS 10000
#define SCOUNT 30
#define DEBUG_LEVEL 1

const unsigned long SENSOR_READ_INTERVAL = 1000;
const unsigned long DATA_PUBLISH_INTERVAL = 5000;
const unsigned long FLOW_CALC_INTERVAL = 1000;
const unsigned long CLEANING_DURATION = 30000;
const unsigned long FLOW_TIMEOUT = 5000;
const float FLOW_RATE_THRESHOLD = 0.1;

const unsigned long SERVO_ACTION_DURATION = 30000;
const unsigned long MOTOR1_RUN_DURATION = 60000;
const unsigned long MOTOR2_RUN_DURATION = 60000;
const unsigned long MOTOR3_RUN_DURATION = 180000;
const float FLOW_START_THRESHOLD = 0.10f;
const float FLOW_STOP_THRESHOLD = 0.05f;
const float ASSUMED_TANK_CAPACITY_LITRES = 20.0f;
// Continuous intake sampling: briefly open the servo, then leave it closed
// before the next sample.  No pump or solenoid is exercised while monitoring.
const unsigned long IDLE_RELAY_PROOF_ON_MS = 5000;
const unsigned long IDLE_RELAY_PROOF_GAP_MS = 5000;
const unsigned long IDLE_RELAY_PROOF_INTERVAL_MS = IDLE_RELAY_PROOF_GAP_MS;

const int SERVO_OPEN_ANGLE = 90;
const int SERVO_CLOSED_ANGLE = 0;

const float TEMP_MIN = 14.0;
const float TEMP_MAX = 60.0;
const float CONDUCTIVITY_MIN = 100.0;
const float CONDUCTIVITY_MAX = 800.0;
const float TURBIDITY_MAX = 200.0;
const float TURBIDITY_MIN = 0.0; 
const float TDS_MIN = 100.0;
const float TDS_MAX = 1000.0;
const float TEMP_COEFFICIENT = 0.02;
float TANK_HIGH_THRESHOLD_PERCENT = 80.0;
float TANK_LOW_THRESHOLD_PERCENT = 20.0;
float TURBIDITY_TRIGGER = 50.0;
const float TDS_CONVERSION_FACTOR = 0.67;
const float PH_MIN_SAFE = 6.3;
const float PH_MAX_SAFE = 8.1;
const float TURBIDITY_TOW_TRIGGER = 29.0;
const float TURBIDITY_CRITICAL_TRIGGER = 350.0;
const float CONDUCTIVITY_SLOPE_LIMIT = 20.0; // uS/cm/min
const unsigned long PROCESS_SUPERVISOR_INTERVAL = 1000;
const unsigned long PROCESS_PUBLISH_INTERVAL = 5000;

const float FLOW_CALIBRATION = 4.5;
const float VREF = 5.0;
const float MAX_SAFE_FLOW = 10.0;
const float MAX_NORMAL_FLOW = 8.0;

// Field-calibration coefficients. Defaults preserve the existing conversion
// rules; update these only from traceable reference-solution measurements.
const float TEMPERATURE_SCALE = 1.0f;
const float TEMPERATURE_OFFSET_C = -0.5f;
const float CONDUCTIVITY_SCALE = 1.0f;
const float CONDUCTIVITY_OFFSET_US_CM = 0.0f;
const float TURBIDITY_SCALE = 1.0f;
const float TURBIDITY_OFFSET_NTU = 0.0f;
const unsigned long BASELINE_MIN_SAMPLES = 60;
const float BASELINE_ALPHA = 0.01f;

// Debug Serial Configuration
#if defined(SERIAL_PORT_USBVIRTUAL)
    #define DEBUG_SERIAL SERIAL_PORT_USBVIRTUAL
#else
    #define DEBUG_SERIAL Serial
#endif

void publishDppLine(const String& line) {
    DEBUG_SERIAL.println(line);
    if (bridgeReady) Bridge.notify("on_mcu_line", line);
}

void pollDppReader() {
    while (Serial1.available() > 0) {
        const char ch = static_cast<char>(Serial1.read());
        if (ch == '\r' || ch == '\n') {
            dppSerialBuffer.trim();
            if (dppSerialBuffer.length() >= 4 &&
                (dppSerialBuffer != activeDppTag || millis() - lastDppTagAt >= DPP_TAG_DEBOUNCE_MS)) {
                activeDppTag = dppSerialBuffer;
                lastDppTagAt = millis();
                publishDppLine("DPP_TAG:" + activeDppTag);
            }
            dppSerialBuffer = "";
        } else if (isPrintable(ch) && dppSerialBuffer.length() < 160) {
            dppSerialBuffer += ch;
        }
    }
}

void publishDppWashEvent(const String& programme) {
    if (activeDppTag.length() == 0 || !dppCycleTracking) return;
    const float cycleVolume = max(0.0f, sensorData.flow_volume - dppCycleStartVolume);
    String payload = "DPP_WASH:" + activeDppTag + "," + programme + ",";
    payload += String(sensorData.temperature, 1) + "," + String(cycleVolume, 1);
    publishDppLine(payload);
    activeDppTag = "";
    dppCycleTracking = false;
}

void beginDppCycleTracking() {
    dppCycleTracking = activeDppTag.length() > 0;
    dppCycleStartVolume = sensorData.flow_volume;
    if (dppCycleTracking) publishDppLine("DPP_CYCLE_START:" + activeDppTag);
}

// ==================== LED VISUALIZATION SYSTEM ====================
struct LEDMapping {
    String processName;
    int led3Red;
    int led3Green;
    int led3Blue;
    int led4Red;
    int led4Green;
    int led4Blue;
    String description;
    int blinkPattern;
};

LEDMapping processLEDs[] = {
    {"MODE_AUTO",        0, 255, 0,     0, 100, 0,   "Automatic Mode - Green", 0},
    {"MODE_MANUAL",      0, 0, 255,     0, 0, 100,   "Manual Mode - Blue", 0},
    {"MODE_SEMI_AUTO",   255, 165, 0,   100, 60, 0,  "Semi-Auto Mode - Orange", 0},
    {"MODE_MAINTENANCE", 255, 0, 255,   100, 0, 100, "Maintenance Mode - Magenta", 1},
    
    {"MOTOR1_START",     0, 255, 0,     0, 0, 0,     "Motor 1 Starting - Green", 2},
    {"MOTOR1_RUNNING",   0, 255, 0,     0, 100, 0,   "Motor 1 Running - Solid Green", 0},
    {"MOTOR1_STOP",      255, 255, 0,   0, 0, 0,     "Motor 1 Stopping - Yellow", 2},
    
    {"MOTOR2_START",     0, 0, 255,     0, 0, 0,     "Motor 2 Starting - Blue", 2},
    {"MOTOR2_RUNNING",   0, 0, 255,     0, 0, 100,   "Motor 2 Running - Solid Blue", 0},
    {"MOTOR2_STOP",      255, 255, 0,   0, 0, 0,     "Motor 2 Stopping - Yellow", 2},
    
    {"MOTOR3_START",     255, 0, 255,   0, 0, 0,     "Motor 3 Starting - Magenta", 2},
    {"MOTOR3_RUNNING",   255, 0, 255,   100, 0, 100, "Motor 3 Running - Solid Magenta", 0},
    {"MOTOR3_STOP",      255, 255, 0,   0, 0, 0,     "Motor 3 Stopping - Yellow", 2},
    
    {"SYSTEM_READY",     0, 255, 0,     0, 100, 0,   "System Ready - Green", 0},
    {"SYSTEM_STANDBY",   0, 0, 255,     0, 0, 100,   "System Standby - Blue", 0},
    {"EMERGENCY_STOP",   255, 0, 0,     255, 0, 0,   "Emergency Stop - Both Red", 2},
    {"SENSOR_ERROR",     255, 0, 0,     255, 255, 0, "Sensor Error - Red/Yellow", 1},
    {"LOW_FLOW",         255, 255, 0,   0, 0, 0,     "Low Flow Warning - Yellow", 1},
    {"HIGH_TURBIDITY",   255, 100, 0,   255, 0, 0,   "High Turbidity - Orange/Red", 1},
    
    {"CYCLE_INITIAL",    0, 255, 0,     0, 50, 0,    "Initial Cycle - Green", 0},
    {"CYCLE_LOW_FLOW",   0, 255, 255,   0, 100, 100, "Low Flow Cycle - Cyan", 0},
    {"CYCLE_MEDIUM_FLOW",255, 255, 0,   100, 100, 0, "Medium Flow Cycle - Yellow", 0},
    {"CYCLE_HIGH_FLOW",  255, 165, 0,   100, 60, 0,  "High Flow Cycle - Orange", 0},
    {"CYCLE_MAINTENANCE",255, 0, 255,   100, 0, 100, "Maintenance Cycle - Magenta", 1},
    {"CYCLE_CALIBRATION",255, 255, 255, 100, 100, 100, "Calibration Cycle - White", 2},
    
    {"SERVO_OPEN",       0, 255, 255,   0, 0, 0,     "Servo Opening", 2},
    {"SERVO_CLOSE",      255, 255, 0,   0, 0, 0,     "Servo Closing", 2},
    {"SERVO_MOVING",     255, 165, 0,   0, 0, 0,     "Servo Moving", 2},
    
    {"SOLENOID1_OPEN",   0, 255, 0,     0, 0, 0,     "Solenoid 1 Opening", 2},
    {"SOLENOID1_CLOSE",  255, 255, 0,   0, 0, 0,     "Solenoid 1 Closing", 2},
    {"SOLENOID1_ACTIVE", 0, 255, 0,     0, 100, 0,   "Solenoid 1 Active", 0},
    
    {"SOLENOID2_OPEN",   0, 0, 255,     0, 0, 0,     "Solenoid 2 Opening", 2},
    {"SOLENOID2_CLOSE",  255, 255, 0,   0, 0, 0,     "Solenoid 2 Closing", 2},
    {"SOLENOID2_ACTIVE", 0, 0, 255,     0, 0, 100,   "Solenoid 2 Active", 0},
    
    {"CLEANING_START",   0, 255, 255,   0, 255, 255, "Cleaning Started", 2},
    {"CLEANING_ACTIVE",  0, 255, 255,   0, 100, 100, "Cleaning Active", 0},
    {"MCU_RESTARTING",   255, 80, 0,     255, 80, 0,  "MCU Restarting - amber pulse", 1},
    {"SEQUENCE_CHECK",   0, 255, 255,    0, 0, 255,   "Sequence Check Running - cyan/blue blink", 2},
    {"SEQUENCE_CHECK_OK",0, 255, 0,      0, 120, 0,   "Sequence Check OK - ready pulse", 1},
    {"SEQUENCE_CHECK_FAIL",255, 0, 0,    255, 255, 0, "Sequence Check Failed", 2},
    {"WIFI_PAIRING",    0, 0, 255,      0, 255, 255, "Wi-Fi Pairing - blue/cyan blink", 2},
    {"WIFI_CONNECTING", 255, 165, 0,    0, 0, 255,   "Wi-Fi Connecting - amber/blue blink", 2},
    {"WIFI_READY",      0, 255, 0,      0, 120, 0,   "Wi-Fi Ready - green pulse", 1},
    {"WIFI_FAILED",     255, 0, 0,      255, 0, 0,   "Wi-Fi Failed - red blink", 2}
};

const int PROCESS_COUNT = sizeof(processLEDs) / sizeof(processLEDs[0]);

// ==================== PIN CONFIGURATION ====================
struct PinConfig {
    const char* name;
    int pin;
    bool activeLow;
    bool logicalState;
    const char* type;
    String description;
};

PinConfig pinConfigs[] = {
    // RGB LED 3
    {"LED3_R", LED3_R_PIN, false, false, "RGB", "RGB LED 3 Red Channel"},
    {"LED3_G", LED3_G_PIN, false, false, "RGB", "RGB LED 3 Green Channel"},
    {"LED3_B", LED3_B_PIN, false, false, "RGB", "RGB LED 3 Blue Channel"},
    
    // RGB LED 4
    {"LED4_R", LED4_R_PIN, false, false, "RGB", "RGB LED 4 Red Channel"},
    {"LED4_G", LED4_G_PIN, false, false, "RGB", "RGB LED 4 Green Channel"},
    {"LED4_B", LED4_B_PIN, false, false, "RGB", "RGB LED 4 Blue Channel"},
    
    // Motors & Relays
    {"MOTOR1", MOTOR1_PIN, false, false, "MOTOR", "Main Circulation Motor - Relay 1"},
    {"MOTOR2", MOTOR2_PIN, false, false, "MOTOR", "Secondary Filtration Motor - Relay 2"},
    {"MOTOR3", MOTOR3_PIN, false, false, "MOTOR", "Emergency Backup Motor - Relay 3"},
    
    // Solenoids
    {"SOLENOID1", SOLENOID1_PIN, false, false, "SOLENOID", "Chemical Dosing Solenoid - Relay 4"},
    {"SOLENOID2", SOLENOID2_PIN, false, false, "SOLENOID", "Fresh Water Inlet Solenoid"},
    
    // Servo
    {"SERVO", SERVO_PIN, false, false, "SERVO", "Flow Control Servo Valve"},
    
    // Built-in LED
    {"LED_BUILTIN", LED_BUILTIN, false, false, "LED", "System Status LED"}
};

// ==================== FUNCTION DECLARATIONS ====================
// Core System Functions
void setup();
void loop();
void initializeSystem();
void performSystemSelfTest();
void resetSystem();

// Sensor Functions
void readAllSensors();
void updateSensorState(SensorState &state, float newValue, unsigned long currentTime, float changeThreshold);
void calibrateSensors();
bool areSensorsValid();
bool coreProcessSensorsValid();
bool sensorChannelValid(uint8_t bit);
float calculateWaterQualityScore();
void updateSensorTrends();
float calculateTrend(float currentValue, unsigned long timeDelta);

// Actuator Control Functions
void setupServo();
void setServoAngle(int angle);
void setServoState(bool state);
void setServoWithLED(int angle);
void updateSystemStatusFromPin(const String& name, bool state);
void setMotorWithLED(int motorPin, String motorName, bool state);

// LED Control Functions
void setRGBLED3(int red, int green, int blue);
void setRGBLED4(int red, int green, int blue);
void setRGBColor(const String& ledName, int red, int green, int blue);
void setProcessLED(String processName);
void publishLEDStatus(String process, String description);
void updateLEDBlinkPattern();
void updateDedicatedStatusLEDs();
void performRGBTest();

// Progressive Cycle System
void initializeProgressiveCycle();
void updateProgressiveCycle();
void advanceToNextCycle();
String getCycleName(CycleState cycle);
void executeCycleActionsWithLED();
void publishCycleStatus();
void calculateCycleEfficiency();

// Automated Control Systems
void automaticSensorBasedControl();
void controlServoFromTurbidity();
void controlSolenoidsFromConductivity();
void controlMotorsFromFlow();
void evaluateWaterQualityTriggers();
void updateAutomaticLEDIndicators();

// Sequence Management
void startSequence();
void startMotorSequenceAfterMonitoring(bool qualityTrigger);
void updateContinuousServoMonitoring();
void updateSequence();
void pauseSequence();
void resumeSequence();
void resetSequence();
void determineSystemPriority();
bool sensorInputsEnabled();
bool manualControlOwnsOutputs();
void updateAlpineFlowController();
void enterAlpineStandby();
void finishAlpineSequence(const String& reason);
void startIdleRelayProof();
void updateIdleRelayProof();
void stopIdleRelayProof();

// Cleaning System
void startCleaningSequence();
void stopCleaningSequence();
void restartCleaningSequence();
void updateCleaningSequence();

// Emergency & Safety
void handleEmergency();
void monitorSystemHealth();
void updateSystemWatchdog();

// Communication Functions
void handleSerialCommunication();
bool handleBridgeCommand(String command);
void processPendingBridgeCommand();
void processSerialCommand(String command);
void processJSONCommand(const String& command);
void publishSensorData();
void publishSystemStatus();
void publishSequenceStatus(bool cleaningActive, int sequenceCount);
void publishEventLog();
void publishDiagnosticData();

void restartMCU();
bool performSequenceCheck();
void startCommissioningCheck();
void updateCommissioningCheck();
void setWifiStatus(const String& status, const String& ssid = "");
void publishConnectivityStatus();
void updateGreywaterProcessSupervisor();
void publishProcessSupervisorStatus();
float conductivityCompensatedTo25C(float conductivity, float temperature);


// Utility Functions
void debugLog(int level, const char* message);
void debugLog(int level, const String& message);
void logSystemEvent(const char* message, int eventType = 0, const String& source = "SYSTEM");
void logSystemEvent(const String& message, int eventType = 0, const String& source = "SYSTEM");
void checkSerialConnection();
bool verifyPinInitialization();
bool isnan_custom(float x);

// Flow Sensor Functions
void flowPulseCounter();
float readFlowSensor();
float readTemperatureSensor();
float readConductivitySensor();
float readTurbiditySensor();
float readTdsSensor();
int readWaterLevelSensor();
void calculateAndPublishFlowVolume();

// Predictive Functions
void updateTurbidityPrediction();
float predictTurbidityWithFlow(float currentFlow, float currentTurbidity);
void triggerPreemptiveCleaning();
void controlServoPredictive();
void enhancedAutomaticControl();
void controlMotorsFromFlowPredictive();
void evaluateWaterQualityPredictive();
void updatePredictiveLEDIndicators();
void schedulePreventiveAction();
void checkScheduledActions();
void publishPredictiveDiagnostics();
void emergencyPredictiveOverride();

// Additional Functions
void setPinByName(const String& name, bool state, int value = -1);
bool getPinStateByName(const String& name);
void getPinInfo(const String& name);
void listAllPins();
void updateLogicalState(const char* name, bool state);
bool getLogicalState(const char* name);
int freeMemory();

// ==================== AUTONOMOUS ENGINE ====================
void updateAutonomousEngine();
void autonomousSelfDiagnostics();
void autonomousFilterOptimization();
void autonomousModeManagement();
void autonomousSelfTuning();
float computeFilterHealth();
void autonomousSensorRecovery();

// ==================== LED PATTERN MANAGER ====================
class LEDPatternManager {
private:
  struct Animation {
    unsigned long lastTick = 0;
    bool state = false;
    uint8_t step = 0;
    float breathAngle = 0.0;
    unsigned long nextChange = 0;
  };

  Animation anim3, anim4;

  // Internal helpers to write to hardware
  void writeLED3(uint8_t r, uint8_t g, uint8_t b) { setRGBLED3(r, g, b); }
  void writeLED4(uint8_t r, uint8_t g, uint8_t b) { setRGBLED4(r, g, b); }

  // Pattern generators
  bool applyHeartbeat(Animation &a, void (LEDPatternManager::*writer)(uint8_t,uint8_t,uint8_t),
                      uint8_t r, uint8_t g, uint8_t b) {
    unsigned long now = millis();
    if (now - a.lastTick < 100) return true;
    a.lastTick = now;
    switch (a.step) {
      case 0: case 2: (this->*writer)(r,g,b); break;
      case 1: case 3: (this->*writer)(0,0,0); break;
    }
    a.step = (a.step + 1) % 4;
    return true;
  }

  bool applyFastBlink(Animation &a, void (LEDPatternManager::*writer)(uint8_t,uint8_t,uint8_t),
                      uint8_t r, uint8_t g, uint8_t b) {
    unsigned long now = millis();
    if (now - a.lastTick < 150) return true;
    a.lastTick = now;
    a.state = !a.state;
    (this->*writer)(a.state ? r : 0, a.state ? g : 0, a.state ? b : 0);
    return true;
  }

  bool applySOS(Animation &a, void (LEDPatternManager::*writer)(uint8_t,uint8_t,uint8_t),
                uint8_t r, uint8_t g, uint8_t b) {
    static const uint8_t seq[] = {0,0,0, 1,1,1, 0,0,0, 2};
    const unsigned long dot = 200, dash = 600, gap = 200, letter = 600, word = 1400;
    unsigned long now = millis();
    if (now < a.nextChange) return true;
    uint8_t sym = seq[a.step];
    if (sym == 2) {
      (this->*writer)(0,0,0);
      a.nextChange = now + word;
      a.step = 0;
      return true;
    }
    bool on = !a.state;
    if (on) {
      (this->*writer)(r,g,b);
      a.nextChange = now + (sym==0 ? dot : dash);
    } else {
      (this->*writer)(0,0,0);
      a.nextChange = now + gap;
    }
    a.state = on;
    if (!on) {
      a.step++;
      if (a.step==3 || a.step==6) a.nextChange = now + letter;
    }
    return true;
  }

  bool applyBreathing(Animation &a, void (LEDPatternManager::*writer)(uint8_t,uint8_t,uint8_t),
                      uint8_t r, uint8_t g, uint8_t b) {
    unsigned long now = millis();
    if (now - a.lastTick < 20) return true;
    a.lastTick = now;
    float bright = (sin(a.breathAngle) + 1.0) / 2.0;
    (this->*writer)((uint8_t)(r*bright), (uint8_t)(g*bright), (uint8_t)(b*bright));
    a.breathAngle += 0.03;
    if (a.breathAngle > TWO_PI) a.breathAngle -= TWO_PI;
    return true;
  }

  bool applySequenceProgress(Animation &a, void (LEDPatternManager::*writer)(uint8_t,uint8_t,uint8_t),
                             uint8_t r, uint8_t g, uint8_t b) {
    int step = systemStatus.sequence_state - SEQ_SERVO_ACTIVE;
    if (step < 0) step = 0;
    unsigned long now = millis();
    if (a.step == 0) {
      if (now - a.lastTick > 1000) {
        a.step = 1;
        a.state = false;
        a.lastTick = now;
      } else {
        (this->*writer)(0,0,0);
        return true;
      }
    }
    if (now - a.lastTick > 200) {
      a.lastTick = now;
      if (a.state) {
        (this->*writer)(0,0,0);
        a.state = false;
        a.step++;
        if (a.step > (step+1)*2) { a.step = 0; a.lastTick = now; }
      } else {
        (this->*writer)(r,g,b);
        a.state = true;
      }
    }
    return true;
  }

  enum Pattern { NONE, HEARTBEAT, FAST_BLINK, SOS, BREATHING, SEQ_PROGRESS };
  Pattern led3Pattern = HEARTBEAT;
  Pattern led4Pattern = HEARTBEAT;

  void updateLED3() {
    uint8_t r=0,g=0,b=0;
    if (!selectPatternAndColor(3, r, g, b)) { writeLED3(r,g,b); return; }
    switch (led3Pattern) {
      case HEARTBEAT:   applyHeartbeat(anim3, &LEDPatternManager::writeLED3, r,g,b); break;
      case FAST_BLINK:  applyFastBlink(anim3, &LEDPatternManager::writeLED3, r,g,b); break;
      case SOS:         applySOS(anim3, &LEDPatternManager::writeLED3, r,g,b); break;
      case BREATHING:   applyBreathing(anim3, &LEDPatternManager::writeLED3, r,g,b); break;
      case SEQ_PROGRESS:applySequenceProgress(anim3, &LEDPatternManager::writeLED3, r,g,b); break;
      default:          writeLED3(r,g,b); break;
    }
  }

  void updateLED4() {
    uint8_t r=0,g=0,b=0;
    if (!selectPatternAndColor(4, r, g, b)) { writeLED4(r,g,b); return; }
    switch (led4Pattern) {
      case HEARTBEAT:   applyHeartbeat(anim4, &LEDPatternManager::writeLED4, r,g,b); break;
      case FAST_BLINK:  applyFastBlink(anim4, &LEDPatternManager::writeLED4, r,g,b); break;
      case SOS:         applySOS(anim4, &LEDPatternManager::writeLED4, r,g,b); break;
      case BREATHING:   applyBreathing(anim4, &LEDPatternManager::writeLED4, r,g,b); break;
      case SEQ_PROGRESS:applySequenceProgress(anim4, &LEDPatternManager::writeLED4, r,g,b); break;
      default:          writeLED4(r,g,b); break;
    }
  }

  bool selectPatternAndColor(int ledID, uint8_t &r, uint8_t &g, uint8_t &b) {
    if (systemStatus.emergency_state) {
      r=255; g=0; b=0;
      if (ledID==3) led3Pattern = SOS;
      if (ledID==4) led4Pattern = SOS;
      return true;
    }
    if (sensorData.turbidity > TURBIDITY_TRIGGER || sensorData.flow_rate < FLOW_RATE_THRESHOLD) {
      r=255; g=165; b=0;
      if (ledID==3) led3Pattern = FAST_BLINK;
      if (ledID==4) led4Pattern = FAST_BLINK;
      return true;
    }
    if (systemStatus.sequence_active || cleaningInProgress) {
      r=0; g=255; b=255;
      if (ledID==3) led3Pattern = SEQ_PROGRESS;
      if (ledID==4) led4Pattern = SEQ_PROGRESS;
      return true;
    }
    if (ledID==3) {
      if (systemStatus.motor1_running) { r=0; g=255; b=0; led3Pattern = HEARTBEAT; return true; }
      else { r=0; g=0; b=0; led3Pattern = NONE; return true; }
    }
    if (ledID==4) {
      if (systemStatus.motor2_running) { r=0; g=255; b=0; led4Pattern = HEARTBEAT; return true; }
      else { r=0; g=0; b=0; led4Pattern = NONE; return true; }
    }
    r=0; g=100; b=0;
    if (ledID==3) led3Pattern = HEARTBEAT;
    if (ledID==4) led4Pattern = HEARTBEAT;
    return true;
  }

public:
  bool managerEnabled = true;

  void update() {
    if (!managerEnabled) return;
    updateLED3();
    updateLED4();
  }
};

LEDPatternManager ledPatternManager;

// ==================== IMPLEMENTATION ====================

// Custom ISNAN implementation
bool isnan_custom(float x) {
    return x != x;
}

// Logging System
void debugLog(int level, const char* message) {
    if (level <= DEBUG_LEVEL && DEBUG_SERIAL) {
        char timestamp[10];
        snprintf(timestamp, sizeof(timestamp), "%08lu", millis());
        DEBUG_SERIAL.print("[");
        DEBUG_SERIAL.print(timestamp);
        DEBUG_SERIAL.print("] ");
        DEBUG_SERIAL.println(message);
    }
}

void debugLog(int level, const String& message) {
    debugLog(level, message.c_str());
}

void logSystemEvent(const char* message, int eventType, const String& source) {
    strncpy(eventHistory[eventIndex].message, message, 119);
    eventHistory[eventIndex].message[119] = '\0';
    eventHistory[eventIndex].timestamp = millis();
    eventHistory[eventIndex].eventType = eventType;
    eventHistory[eventIndex].source = source;
    eventIndex = (eventIndex + 1) % EVENT_HISTORY_SIZE;
    
    if (eventType >= 2) { // Error or Emergency
        systemStatus.error_count++;
        systemStatus.last_error = String(message);
    }
    
    if (DEBUG_SERIAL) {
        const char* typeStr[] = {"INFO", "WARN", "ERROR", "EMERG", "DEBUG"};
        DEBUG_SERIAL.print("[");
        DEBUG_SERIAL.print(millis());
        DEBUG_SERIAL.print("] ");
        DEBUG_SERIAL.print(typeStr[eventType]);
        DEBUG_SERIAL.print(" (");
        DEBUG_SERIAL.print(source);
        DEBUG_SERIAL.print("): ");
        DEBUG_SERIAL.println(message);
    }
}

void logSystemEvent(const String& message, int eventType, const String& source) {
    logSystemEvent(message.c_str(), eventType, source);
}

// Servo Control
void setupServo() {
    waterServo.attach(SERVO_PIN);
    waterServo.write(SERVO_CLOSED_ANGLE);
    currentServoAngle = SERVO_CLOSED_ANGLE;
    systemStatus.servo_angle = SERVO_CLOSED_ANGLE;
    systemStatus.servo_state = false;
    logSystemEvent("Servo initialized and set to closed position", 0, "SERVO");
}

void setServoAngle(int angle) {
    angle = constrain(angle, 0, 180);
    waterServo.write(angle);
    currentServoAngle = angle;
    systemStatus.servo_angle = angle;
    systemStatus.servo_state = (angle > SERVO_CLOSED_ANGLE);
    servoLedPulseUntil = millis() + 2000;
    // UNO Q LED3 is dedicated to servo action: green=open, blue=closed.
    setRGBLED3(0, systemStatus.servo_state ? 255 : 0,
               systemStatus.servo_state ? 0 : 255);
    
    DEBUG_SERIAL.print("Servo set to ");
    DEBUG_SERIAL.print(angle);
    DEBUG_SERIAL.println(" degrees");
    
    lastServoActionTime = millis();
}

void setServoState(bool state) {
    if (state) {
        setServoAngle(SERVO_OPEN_ANGLE);
        logSystemEvent("Servo opened manually", 0, "SERVO");
    } else {
        setServoAngle(SERVO_CLOSED_ANGLE);
        logSystemEvent("Servo closed manually", 0, "SERVO");
    }
}

void setServoWithLED(int angle) {
    if (angle > currentServoAngle) {
        setProcessLED("SERVO_OPEN");
    } else if (angle < currentServoAngle) {
        setProcessLED("SERVO_CLOSE");
    }
    
    waterServo.write(angle);
    currentServoAngle = angle;
    
    // Show moving state
    setProcessLED("SERVO_MOVING");
    delay(500); // Show moving state briefly
    
    systemStatus.servo_state = (angle > SERVO_CLOSED_ANGLE);
    systemStatus.servo_angle = angle;
    
    // Return to appropriate state
    if (systemStatus.servo_state) {
        setProcessLED("SOLENOID1_ACTIVE");
    } else {
        setProcessLED("SYSTEM_STANDBY");
    }
}

// Motor Control with LED Feedback
void setMotorWithLED(int motorPin, String motorName, bool state) {
    String process = motorName + (state ? "_START" : "_STOP");
    setProcessLED(process);
    
    digitalWrite(motorPin, state ? HIGH : LOW);
    relayLedPulseUntil = millis() + 1200;
    if (!state) {
        relayLedRed = 255; relayLedGreen = 140; relayLedBlue = 0;
    } else if (motorName == "MOTOR1") {
        relayLedRed = 0; relayLedGreen = 255; relayLedBlue = 0;
    } else if (motorName == "MOTOR2") {
        relayLedRed = 0; relayLedGreen = 80; relayLedBlue = 255;
    } else {
        relayLedRed = 220; relayLedGreen = 0; relayLedBlue = 255;
    }
    
    // Update running state after short delay
    if (state) {
        delay(100);
        setProcessLED(motorName + "_RUNNING");
    }
    
    // Update system status
    if (motorName == "MOTOR1") {
        systemStatus.motor1_running = state;
        if (state) motor1StartTime = millis();
    } else if (motorName == "MOTOR2") {
        systemStatus.motor2_running = state;
        if (state) motor2StartTime = millis();
    } else if (motorName == "MOTOR3") {
        systemStatus.motor3_running = state;
        if (state) motor3StartTime = millis();
    }
    
    logSystemEvent(motorName + (state ? " started with LED feedback" : " stopped with LED feedback"), 
                   0, "MOTOR");
}

// LED Control System
void setRGBLED3(int red, int green, int blue) {
    analogWrite(LED3_R_PIN, constrain(red, 0, 255));
    analogWrite(LED3_G_PIN, constrain(green, 0, 255));
    analogWrite(LED3_B_PIN, constrain(blue, 0, 255));
}

void setRGBLED4(int red, int green, int blue) {
    analogWrite(LED4_R_PIN, constrain(red, 0, 255));
    analogWrite(LED4_G_PIN, constrain(green, 0, 255));
    analogWrite(LED4_B_PIN, constrain(blue, 0, 255));
}

void setRGBColor(const String& ledName, int red, int green, int blue) {
    if (ledName == "LED3") {
        setRGBLED3(red, green, blue);
    } else if (ledName == "LED4") {
        setRGBLED4(red, green, blue);
    }
    
    DEBUG_SERIAL.print("RGB ");
    DEBUG_SERIAL.print(ledName);
    DEBUG_SERIAL.print(" set to (");
    DEBUG_SERIAL.print(red);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(green);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(blue);
    DEBUG_SERIAL.println(")");
}

void setProcessLED(String processName) {
    for (int i = 0; i < PROCESS_COUNT; i++) {
        if (processLEDs[i].processName == processName) {
            // Send LED status to dashboard
            publishLEDStatus(processName, processLEDs[i].description);
            updateDedicatedStatusLEDs();
            return;
        }
    }
    
    // Default to system ready if process not found
    updateDedicatedStatusLEDs();
}

void updateDedicatedStatusLEDs() {
    static unsigned long lastBlink = 0;
    static bool blinkOn = false;
    unsigned long now = millis();
    if (now - lastBlink >= 300) {
        lastBlink = now;
        blinkOn = !blinkOn;
    }

    // Continuous, non-blocking heartbeat. The triangular wave avoids delay()
    // so Bridge traffic, sensor sampling, and relay sequencing remain live.
    unsigned int breathPhase = (now / 7) % 510;
    int breathLevel = breathPhase <= 255 ? breathPhase : 510 - breathPhase;
    breathLevel = 20 + ((breathLevel * 160) / 255);
    bool fastFlicker = ((now / 90) % 2) == 0;
    bool alertFlicker = ((now / 140) % 2) == 0;

    // Emergency owns both controllable RGB indicators.
    if (systemStatus.emergency_state) {
        int emergencyLevel = alertFlicker ? 255 : 0;
        setRGBLED3(emergencyLevel, 0, 0);
        setRGBLED4(emergencyLevel, 0, 0);
        return;
    }

    // LED3: fast bright flicker during servo movement, then a continuing
    // green(open)/blue(closed) breathing heartbeat while monitoring.
    bool servoOpen = systemStatus.servo_state;
    int servoLevel = (now < servoLedPulseUntil) ? (fastFlicker ? 255 : 0) : breathLevel;
    setRGBLED3(0, servoOpen ? servoLevel : 0, servoOpen ? 0 : servoLevel);

    // LED4 rapidly flickers in the active relay's color at every sequence
    // boundary, then returns to a visible turbidity-monitor heartbeat.
    if (now < relayLedPulseUntil) {
        setRGBLED4(fastFlicker ? relayLedRed : 0,
                   fastFlicker ? relayLedGreen : 0,
                   fastFlicker ? relayLedBlue : 0);
    } else if (isnan_custom(sensorData.turbidity)) {
        setRGBLED4(blinkOn ? 180 : 0, blinkOn ? 80 : 0, 0);
    } else if (sensorData.turbidity >= TURBIDITY_TRIGGER) {
        setRGBLED4(alertFlicker ? 255 : 0, 0, 0);
    } else {
        setRGBLED4(0, breathLevel / 2, breathLevel);
    }
}

void publishLEDStatus(String process, String description) {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("LED_STATUS:");
    DEBUG_SERIAL.print(process);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(description);
    DEBUG_SERIAL.println();
}

void updateLEDBlinkPattern() {
    static unsigned long lastBlinkUpdate = 0;
    static bool blinkState = false;
    
    if (millis() - lastBlinkUpdate < 500) return;
    
    blinkState = !blinkState;
    
    // Simple blink implementation - can be enhanced for different patterns
    if (blinkState) {
        // For blinking patterns, temporarily adjust brightness
        // This is a simplified version
    }
    
    lastBlinkUpdate = millis();
}

void performRGBTest() {
    setRGBLED3(255, 0, 0); delay(300);
    setRGBLED3(0, 255, 0); delay(300);
    setRGBLED3(0, 0, 255); delay(300);
    setRGBLED3(0, 0, 0);
    
    setRGBLED4(255, 0, 0); delay(300);
    setRGBLED4(0, 255, 0); delay(300);
    setRGBLED4(0, 0, 255); delay(300);
    setRGBLED4(0, 0, 0);
    
    delay(100);
    debugLog(2, "RGB test sequence completed");
}

// Progressive Cycle System Implementation
void initializeProgressiveCycle() {
    progressiveCycle.currentCycle = CYCLE_INITIAL;
    progressiveCycle.currentCycleIndex = 0;
    progressiveCycle.cycleStartTime = millis();
    progressiveCycle.nextTriggerTime = millis() + progressiveCycle.cycleIntervals[0];
    progressiveCycle.cycleIterations = 0;
    progressiveCycle.efficiencyScore = 0.0;
    
    logSystemEvent("Progressive cycle initialized - Starting with Initial phase", 0, "CYCLE");
}

void updateProgressiveCycle() {
    if (!progressiveCycle.autoAdvance || systemStatus.emergency_state) return;
    
    unsigned long currentTime = millis();
    
    // Check if it's time to advance to next cycle
    if (currentTime >= progressiveCycle.nextTriggerTime) {
        advanceToNextCycle();
    }
    
    // Check volume-based triggers
    if (sensorData.flow_volume >= progressiveCycle.volumeThresholds[progressiveCycle.currentCycleIndex]) {
        debugLog(1, "Volume threshold reached - advancing cycle");
        advanceToNextCycle();
    }
    
    // Execute cycle-specific actions with LED feedback
    executeCycleActionsWithLED();
    
    // Calculate cycle efficiency
    if (currentTime - progressiveCycle.cycleStartTime > 30000) {
        calculateCycleEfficiency();
    }
}

void advanceToNextCycle() {
    progressiveCycle.currentCycleIndex = (progressiveCycle.currentCycleIndex + 1) % 6;
    progressiveCycle.cycleIterations++;
    
    // Update cycle state
    switch(progressiveCycle.currentCycleIndex) {
        case 0: progressiveCycle.currentCycle = CYCLE_INITIAL; break;
        case 1: progressiveCycle.currentCycle = CYCLE_LOW_FLOW; break;
        case 2: progressiveCycle.currentCycle = CYCLE_MEDIUM_FLOW; break;
        case 3: progressiveCycle.currentCycle = CYCLE_HIGH_FLOW; break;
        case 4: progressiveCycle.currentCycle = CYCLE_MAINTENANCE; break;
        case 5: progressiveCycle.currentCycle = CYCLE_CALIBRATION; break;
    }
    
    progressiveCycle.cycleStartTime = millis();
    progressiveCycle.nextTriggerTime = millis() + progressiveCycle.cycleIntervals[progressiveCycle.currentCycleIndex];
    
    systemStatus.sequence_count++;
    
    String cycleName = getCycleName(progressiveCycle.currentCycle);
    logSystemEvent("Cycle advanced to: " + cycleName + " | Next trigger: " + 
                  String(progressiveCycle.nextTriggerTime - millis()) + "ms", 0, "CYCLE");
    
    // Publish cycle update
    publishCycleStatus();
}

String getCycleName(CycleState cycle) {
    switch(cycle) {
        case CYCLE_INITIAL: return "INITIAL";
        case CYCLE_LOW_FLOW: return "LOW_FLOW";
        case CYCLE_MEDIUM_FLOW: return "MEDIUM_FLOW";
        case CYCLE_HIGH_FLOW: return "HIGH_FLOW";
        case CYCLE_MAINTENANCE: return "MAINTENANCE";
        case CYCLE_CALIBRATION: return "CALIBRATION";
        default: return "UNKNOWN";
    }
}

void executeCycleActionsWithLED() {
    String cycleProcess = "CYCLE_" + getCycleName(progressiveCycle.currentCycle);
    
    switch(progressiveCycle.currentCycle) {
        case CYCLE_INITIAL:
            if (!systemStatus.motor1_running) setMotorWithLED(MOTOR1_PIN, "MOTOR1", true);
            break;
            
        case CYCLE_LOW_FLOW:
            if (!systemStatus.motor1_running) setMotorWithLED(MOTOR1_PIN, "MOTOR1", true);
            if (!systemStatus.solenoid1_status) {
                setProcessLED("SOLENOID1_OPEN");
                digitalWrite(SOLENOID1_PIN, HIGH);
                systemStatus.solenoid1_status = true;
                delay(100);
                setProcessLED("SOLENOID1_ACTIVE");
            }
            break;
            
        case CYCLE_MEDIUM_FLOW:
            if (!systemStatus.motor2_running) setMotorWithLED(MOTOR2_PIN, "MOTOR2", true);
            if (!systemStatus.solenoid1_status) {
                setProcessLED("SOLENOID1_OPEN");
                digitalWrite(SOLENOID1_PIN, HIGH);
                systemStatus.solenoid1_status = true;
            }
            if (!systemStatus.solenoid2_status) {
                setProcessLED("SOLENOID2_OPEN");
                digitalWrite(SOLENOID2_PIN, HIGH);
                systemStatus.solenoid2_status = true;
            }
            break;
            
        case CYCLE_HIGH_FLOW:
            if (!systemStatus.motor1_running) setMotorWithLED(MOTOR1_PIN, "MOTOR1", true);
            if (!systemStatus.motor2_running) setMotorWithLED(MOTOR2_PIN, "MOTOR2", true);
            if (!systemStatus.motor3_running) setMotorWithLED(MOTOR3_PIN, "MOTOR3", true);
            break;
            
        case CYCLE_MAINTENANCE:
            // Run maintenance procedures
            setProcessLED("MODE_MAINTENANCE");
            performSystemSelfTest();
            break;
            
        case CYCLE_CALIBRATION:
            // Run calibration procedures
            setProcessLED("CYCLE_CALIBRATION");
            calibrateSensors();
            break;
    }
    
    setProcessLED(cycleProcess);
}

void calculateCycleEfficiency() {
    // Calculate efficiency based on water quality, flow rate, and energy usage
    float qualityEfficiency = sensorData.quality_score;
    float flowEfficiency = constrain(sensorData.flow_rate / MAX_NORMAL_FLOW, 0.0, 1.0);
    float consistencyEfficiency = 1.0 - (abs(turbState.changeRate) / 10.0);
    
    progressiveCycle.efficiencyScore = (qualityEfficiency + flowEfficiency + consistencyEfficiency) / 3.0;
    systemStatus.system_efficiency = progressiveCycle.efficiencyScore;
}

void publishCycleStatus() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("CYCLE_STATUS:");
    DEBUG_SERIAL.print(getCycleName(progressiveCycle.currentCycle));
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(progressiveCycle.currentCycleIndex);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(progressiveCycle.nextTriggerTime - millis());
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.flow_volume);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(progressiveCycle.volumeThresholds[progressiveCycle.currentCycleIndex]);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(progressiveCycle.efficiencyScore, 2);
    DEBUG_SERIAL.println();
}

// Communication System
void handleSerialCommunication() {
    while (DEBUG_SERIAL && DEBUG_SERIAL.available()) {
        String command = DEBUG_SERIAL.readStringUntil('\n');
        command.trim();
        
        if (command.length() > 0) {
            debugLog(3, "Received command: " + command);
            
            // Check if it's JSON command
            if (command.startsWith("{") && command.endsWith("}")) {
                processJSONCommand(command);
            } else {
                processSerialCommand(command);
            }
        }
    }
}

// App Lab runs Python on the UNO Q Linux processor.  Bridge provides the
// internal MCU link, replacing the USB/COM port used by the desktop V2.2 app.
bool handleBridgeCommand(String command) {
    command.trim();
    if (command.length() == 0) return false;
    if (bridgeCommandPending) return false;
    command.toCharArray(pendingBridgeCommand, sizeof(pendingBridgeCommand));
    bridgeCommandPending = true;
    // Return from the RPC worker immediately. All actuator/state work executes
    // in loop(), under the same deterministic owner as USB serial commands.
    return true;
}

void processPendingBridgeCommand() {
    if (!bridgeCommandPending) return;
    String command(pendingBridgeCommand);
    pendingBridgeCommand[0] = '\0';
    bridgeCommandPending = false;
    command.trim();
    if (command.startsWith("{") && command.endsWith("}")) processJSONCommand(command);
    else processSerialCommand(command);
}


// SIMPELLER MCU CONTROL IMPLEMENTATION START
void restartMCU() {
    // A supervisor-requested reset must leave the plant safe even if the MCU
    // takes longer than expected to re-enumerate.
    resetSystem();
    publishSystemStatus();
    setProcessLED("MCU_RESTARTING");
    DEBUG_SERIAL.println("CMD_ACK:MCU_RESTART");
    DEBUG_SERIAL.flush();
    delay(350);
#if defined(ARDUINO_ARCH_MBED) || defined(ARDUINO_ARCH_STM32)
    NVIC_SystemReset();
#else
    void (*resetFunc)(void) = 0;
    resetFunc();
#endif
}

bool performSequenceCheck() {
    sequenceCheckRunning = true;
    sequenceCheckStartedAt = millis();
    setProcessLED("SEQUENCE_CHECK");
    bool sensorsOk = areSensorsValid();
    publishSensorData();
    publishSystemStatus();
    publishDiagnosticData();
    bool ok = sensorsOk && !systemStatus.emergency_state;
    setProcessLED(ok ? "SEQUENCE_CHECK_OK" : "SEQUENCE_CHECK_FAIL");
    DEBUG_SERIAL.print("SEQUENCE_CHECK_RESULT:");
    DEBUG_SERIAL.print(ok ? "OK" : "FAIL");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(MCU_SERIAL_NUMBER);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.println(millis() - sequenceCheckStartedAt);
    sequenceCheckRunning = false;
    return ok;
}

void startCommissioningCheck() {
    if (systemStatus.emergency_state || systemStatus.sequence_active || cleaningInProgress) {
        DEBUG_SERIAL.println("COMMISSIONING_STATUS:BLOCKED_BUSY");
        return;
    }
    digitalWrite(MOTOR1_PIN, LOW); digitalWrite(MOTOR2_PIN, LOW); digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW); digitalWrite(SOLENOID2_PIN, LOW);
    setServoAngle(SERVO_CLOSED_ANGLE);
    commissioningActive = true;
    commissioningStep = 0;
    commissioningStepStarted = millis();
    DEBUG_SERIAL.println("COMMISSIONING_STATUS:STARTED");
}

void updateCommissioningCheck() {
    if (!commissioningActive) return;
    if (systemStatus.emergency_state) {
        commissioningActive = false;
        digitalWrite(MOTOR1_PIN, LOW); digitalWrite(MOTOR2_PIN, LOW); digitalWrite(MOTOR3_PIN, LOW);
        digitalWrite(SOLENOID1_PIN, LOW); digitalWrite(SOLENOID2_PIN, LOW);
        setServoAngle(SERVO_CLOSED_ANGLE);
        DEBUG_SERIAL.println("COMMISSIONING_STATUS:ABORTED_EMERGENCY");
        return;
    }
    if (millis() - commissioningStepStarted < 500) return;

    digitalWrite(MOTOR1_PIN, LOW); digitalWrite(MOTOR2_PIN, LOW); digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW); digitalWrite(SOLENOID2_PIN, LOW);
    setServoAngle(SERVO_CLOSED_ANGLE);
    commissioningStep++;
    commissioningStepStarted = millis();
    switch (commissioningStep) {
        case 1: digitalWrite(MOTOR1_PIN, HIGH); DEBUG_SERIAL.println("COMMISSIONING_STEP:MOTOR1"); break;
        case 2: digitalWrite(MOTOR2_PIN, HIGH); DEBUG_SERIAL.println("COMMISSIONING_STEP:MOTOR2"); break;
        case 3: digitalWrite(MOTOR3_PIN, HIGH); DEBUG_SERIAL.println("COMMISSIONING_STEP:MOTOR3"); break;
        case 4: digitalWrite(SOLENOID1_PIN, HIGH); DEBUG_SERIAL.println("COMMISSIONING_STEP:SOLENOID1"); break;
        case 5: digitalWrite(SOLENOID2_PIN, HIGH); DEBUG_SERIAL.println("COMMISSIONING_STEP:SOLENOID2"); break;
        case 6: setServoAngle(SERVO_OPEN_ANGLE); DEBUG_SERIAL.println("COMMISSIONING_STEP:SERVO"); break;
        default:
            commissioningActive = false;
            systemStatus.motor1_running = false; systemStatus.motor2_running = false; systemStatus.motor3_running = false;
            systemStatus.solenoid1_status = false; systemStatus.solenoid2_status = false;
            DEBUG_SERIAL.println("COMMISSIONING_STATUS:OK");
            bootSelfTestComplete = true;
            break;
    }
}

void setWifiStatus(const String& status, const String& ssid) {
    wifiPairingStatus = status;
    wifiPairingStatus.toUpperCase();
    wifiSsidLabel = ssid;
    if (wifiPairingStatus == "PAIRING") {
        setProcessLED("WIFI_PAIRING");
    } else if (wifiPairingStatus == "CONNECTING") {
        setProcessLED("WIFI_CONNECTING");
    } else if (wifiPairingStatus == "READY" || wifiPairingStatus == "CONNECTED") {
        setProcessLED("WIFI_READY");
    } else if (wifiPairingStatus == "FAILED") {
        setProcessLED("WIFI_FAILED");
    } else {
        setProcessLED("SYSTEM_READY");
    }
    publishConnectivityStatus();
}

void publishConnectivityStatus() {
    static unsigned long lastVersionBridgePublish = 0;
    String connectivityPayload = "CONNECTIVITY_STATUS:";
    connectivityPayload += MCU_SERIAL_NUMBER;
    connectivityPayload += "," + wifiPairingStatus;
    connectivityPayload += "," + wifiSsidLabel;
    connectivityPayload += "," + String(millis());
    connectivityPayload += "," + String(++routerHeartbeatCounter);
    connectivityPayload += "," + String(systemStatus.loop_time_ms);

    String versionPayload = "FIRMWARE_VERSION:";
    versionPayload += MCU_SERIAL_NUMBER;
    versionPayload += ",smartsink_unoq,";
    versionPayload += FIRMWARE_VERSION;
    versionPayload += ",REV_U";

    // Alpine V2.2 arbitration runs on the MCU. Forward its authoritative
    // priority so the Linux dashboard cannot invent or reorder the sequence.
    String systemPayload = "SYSTEM_STATUS:";
    systemPayload += systemStatus.emergency_state ? "EMERGENCY" : "NORMAL";
    systemPayload += "," + String((int)systemStatus.system_mode);
    systemPayload += "," + String(systemStatus.sequence_active ? "ACTIVE" : "IDLE");
    systemPayload += "," + String((int)systemStatus.current_priority);
    systemPayload += "," + String(systemStatus.loop_time_ms);
    systemPayload += "," + String(systemStatus.cleaning_sequence_count);
    systemPayload += "," + String(cleaningInProgress ? "CLEANING" : "IDLE");
    systemPayload += "," + String(systemStatus.system_efficiency, 2);

    String actuatorPayload = "ACTUATOR_STATUS:";
    actuatorPayload += String((int)systemStatus.sequence_state);
    actuatorPayload += "," + String(systemStatus.motor1_running ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.motor2_running ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.motor3_running ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.solenoid1_status ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.solenoid2_status ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.servo_state ? 1 : 0);
    actuatorPayload += "," + String(systemStatus.servo_angle);

    // Identity travels with periodic telemetry so dashboard verification does
    // not depend on a request/reply RPC being available at that exact moment.
    Bridge.notify("on_mcu_line", connectivityPayload);
    Bridge.notify("on_mcu_line", systemPayload);
    Bridge.notify("on_mcu_line", actuatorPayload);
    // Identity changes only after a flash. Publishing it on every five-second
    // heartbeat can fill RouterBridge's synchronous queue when Linux briefly
    // pauses, which stalls the MCU control loop. Send it at boot and once per
    // minute; VERSION still returns it immediately on demand.
    unsigned long now = millis();
    if (lastVersionBridgePublish == 0 || now - lastVersionBridgePublish >= 60000) {
        Bridge.notify("on_mcu_line", versionPayload);
        lastVersionBridgePublish = now;
    }
    if (DEBUG_SERIAL && DEBUG_SERIAL.availableForWrite()) {
        DEBUG_SERIAL.println(connectivityPayload);
        DEBUG_SERIAL.println(versionPayload);
    }
}
// SIMPELLER MCU CONTROL IMPLEMENTATION END

void processSerialCommand(String command) {
    // Send immediate acknowledgment
    DEBUG_SERIAL.println("CMD_ACK:" + command);
    
    // Enhanced command set with all features
    if (command == "VERSION") {
        String versionPayload = "FIRMWARE_VERSION:";
        versionPayload += MCU_SERIAL_NUMBER;
        versionPayload += ",smartsink_unoq,";
        versionPayload += FIRMWARE_VERSION;
        versionPayload += ",REV_U";
        // Commands may arrive through USB serial or the UNO Q RouterBridge.
        // Publish on both transports so the dashboard reports the MCU binary
        // that is actually running rather than a cached application label.
        Bridge.notify("on_mcu_line", versionPayload);
        DEBUG_SERIAL.println(versionPayload);
    }
    else if (command == "MCU_RESTART") {
        restartMCU();
    }
    else if (command == "SEQUENCE_CHECK") {
        bool ok = performSequenceCheck();
        DEBUG_SERIAL.println(ok ? "CMD_ACK:SEQUENCE_CHECK_OK" : "CMD_ACK:SEQUENCE_CHECK_FAIL");
    }
    else if (command == "COMMISSIONING_CHECK") {
        startCommissioningCheck();
    }
    else if (command == "SEQUENCE_START") {
        alpineContinuousMonitoring = true;
        startSequence();
        DEBUG_SERIAL.println("SEQUENCE_START_SUCCESS");
    }
    else if (command == "IDLE_RELAY_PROOF") {
        startIdleRelayProof();
        DEBUG_SERIAL.println(idleRelayProofActive ? "IDLE_RELAY_PROOF_STARTED" : "IDLE_RELAY_PROOF_BLOCKED");
    }
    else if (command == "SEQUENCE_STOP") {
        // Stopping treatment returns to continuous intake monitoring; it does
        // not disable the monitor itself.
        alpineContinuousMonitoring = true;
        resetSequence();
        DEBUG_SERIAL.println("SEQUENCE_STOP_SUCCESS");
    }
    else if (command == "SEQUENCE_PAUSE") {
        pauseSequence();
        DEBUG_SERIAL.println("SEQUENCE_PAUSE_SUCCESS");
    }
    else if (command == "SEQUENCE_RESUME") {
        resumeSequence();
        DEBUG_SERIAL.println("SEQUENCE_RESUME_SUCCESS");
    }
    else if (command == "RESET_PERIPHERALS") {
        resetSequence();
        stopCleaningSequence();
        DEBUG_SERIAL.println("RESET_PERIPHERALS_SUCCESS");
    }
    else if (command == "EMERGENCY_STOP") {
        manualEmergencyLatched = true;
        systemStatus.emergency_state = true;
        systemStatus.system_state = EMERGENCY;
        digitalWrite(MOTOR1_PIN, LOW); digitalWrite(MOTOR2_PIN, LOW); digitalWrite(MOTOR3_PIN, LOW);
        digitalWrite(SOLENOID1_PIN, LOW); digitalWrite(SOLENOID2_PIN, LOW);
        setServoAngle(SERVO_CLOSED_ANGLE);
        DEBUG_SERIAL.println("EMERGENCY_STOP_SUCCESS");
    }
    else if (command == "EMERGENCY_RESET") {
        bool safe = !sensorInputsEnabled() ||
                    (areSensorsValid() && sensorData.water_level > 15 &&
                     sensorData.water_level <= 95 && sensorData.flow_rate <= 25.0);
        if (safe) {
            manualEmergencyLatched = false;
            systemStatus.emergency_state = false;
            systemStatus.system_state = NORMAL;
            DEBUG_SERIAL.println("EMERGENCY_RESET_SUCCESS");
        } else {
            DEBUG_SERIAL.println("EMERGENCY_RESET_BLOCKED_UNSAFE");
        }
    }
    else if (command == "SENSOR_PROFILE:NONE") {
        sensorProfile = SENSOR_PROFILE_NONE;
        g_consecutivePoorReadings = 0;
        g_consecutivePoorPredictions = 0;
        DEBUG_SERIAL.println("CONFIG_PERSIST:SENSOR_PROFILE,NONE");
    }
    else if (command == "SENSOR_PROFILE:CONNECTED") {
        sensorProfile = SENSOR_PROFILE_CONNECTED;
        DEBUG_SERIAL.println("CONFIG_PERSIST:SENSOR_PROFILE,CONNECTED");
    }
    else if (command == "SENSOR_PROFILE?") {
        DEBUG_SERIAL.println(sensorInputsEnabled() ? "SENSOR_PROFILE_STATUS:CONNECTED" : "SENSOR_PROFILE_STATUS:NONE");
    }
    else if (command.startsWith("WIFI_STATUS ")) {
        String payload = command.substring(12);
        int split = payload.indexOf(':');
        String status = split >= 0 ? payload.substring(0, split) : payload;
        String ssid = split >= 0 ? payload.substring(split + 1) : "";
        setWifiStatus(status, ssid);
        DEBUG_SERIAL.println("CMD_ACK:WIFI_STATUS");
    }
    else if (command == "GET_CONNECTIVITY") {
        publishConnectivityStatus();
    }
    else if (command == "MOTOR1_ON") {
        systemStatus.motor1_manual_override = true;
        setMotorWithLED(MOTOR1_PIN, "MOTOR1", true);
        DEBUG_SERIAL.println("MOTOR1_ON_SUCCESS");
    }
    else if (command == "MOTOR1_OFF") {
        systemStatus.motor1_manual_override = true;
        setMotorWithLED(MOTOR1_PIN, "MOTOR1", false);
        DEBUG_SERIAL.println("MOTOR1_OFF_SUCCESS");
    }
    else if (command == "MOTOR2_ON") {
        systemStatus.motor2_manual_override = true;
        setMotorWithLED(MOTOR2_PIN, "MOTOR2", true);
        DEBUG_SERIAL.println("MOTOR2_ON_SUCCESS");
    }
    else if (command == "MOTOR2_OFF") {
        systemStatus.motor2_manual_override = true;
        setMotorWithLED(MOTOR2_PIN, "MOTOR2", false);
        DEBUG_SERIAL.println("MOTOR2_OFF_SUCCESS");
    }
    else if (command == "MOTOR3_ON") {
        systemStatus.motor3_manual_override = true;
        setMotorWithLED(MOTOR3_PIN, "MOTOR3", true);
        DEBUG_SERIAL.println("MOTOR3_ON_SUCCESS");
    }
    else if (command == "MOTOR3_OFF") {
        systemStatus.motor3_manual_override = true;
        setMotorWithLED(MOTOR3_PIN, "MOTOR3", false);
        DEBUG_SERIAL.println("MOTOR3_OFF_SUCCESS");
    }
    else if (command == "SOLENOID1_ON") {
        systemStatus.solenoid1_manual_override = true;
        setProcessLED("SOLENOID1_OPEN");
        digitalWrite(SOLENOID1_PIN, HIGH);
        systemStatus.solenoid1_status = true;
        relayLedRed = 0; relayLedGreen = 255; relayLedBlue = 180;
        relayLedPulseUntil = millis() + 1200;
        delay(100);
        setProcessLED("SOLENOID1_ACTIVE");
        DEBUG_SERIAL.println("SOLENOID1_ON_SUCCESS");
    }
    else if (command == "SOLENOID1_OFF") {
        systemStatus.solenoid1_manual_override = true;
        setProcessLED("SOLENOID1_CLOSE");
        digitalWrite(SOLENOID1_PIN, LOW);
        systemStatus.solenoid1_status = false;
        relayLedRed = 255; relayLedGreen = 140; relayLedBlue = 0;
        relayLedPulseUntil = millis() + 1200;
        DEBUG_SERIAL.println("SOLENOID1_OFF_SUCCESS");
    }
    else if (command == "SOLENOID2_ON") {
        systemStatus.solenoid2_manual_override = true;
        setProcessLED("SOLENOID2_OPEN");
        digitalWrite(SOLENOID2_PIN, HIGH);
        systemStatus.solenoid2_status = true;
        relayLedRed = 180; relayLedGreen = 0; relayLedBlue = 255;
        relayLedPulseUntil = millis() + 1200;
        delay(100);
        setProcessLED("SOLENOID2_ACTIVE");
        DEBUG_SERIAL.println("SOLENOID2_ON_SUCCESS");
    }
    else if (command == "SOLENOID2_OFF") {
        systemStatus.solenoid2_manual_override = true;
        setProcessLED("SOLENOID2_CLOSE");
        digitalWrite(SOLENOID2_PIN, LOW);
        systemStatus.solenoid2_status = false;
        relayLedRed = 255; relayLedGreen = 140; relayLedBlue = 0;
        relayLedPulseUntil = millis() + 1200;
        DEBUG_SERIAL.println("SOLENOID2_OFF_SUCCESS");
    }
    else if (command == "MODE_AUTO") {
        systemStatus.system_mode = AUTOMATIC;
        systemStatus.motor1_manual_override = false;
        systemStatus.motor2_manual_override = false;
        systemStatus.motor3_manual_override = false;
        systemStatus.solenoid1_manual_override = false;
        systemStatus.solenoid2_manual_override = false;
        systemStatus.servo_manual_override = false;
        setProcessLED("MODE_AUTO");
        DEBUG_SERIAL.println("MODE_AUTO_SUCCESS");
        logSystemEvent("System mode set to AUTOMATIC", 0, "MODE");
    }
    else if (command == "MODE_MANUAL") {
        systemStatus.system_mode = MANUAL;
        setProcessLED("MODE_MANUAL");
        DEBUG_SERIAL.println("MODE_MANUAL_SUCCESS");
        logSystemEvent("System mode set to MANUAL", 0, "MODE");
    }
    else if (command == "MODE_SEMI_AUTO") {
        systemStatus.system_mode = SEMI_AUTO;
        setProcessLED("MODE_SEMI_AUTO");
        DEBUG_SERIAL.println("MODE_SEMI_AUTO_SUCCESS");
        logSystemEvent("System mode set to SEMI-AUTO", 0, "MODE");
    }
    else if (command == "MODE_MAINTENANCE") {
        systemStatus.system_mode = MAINTENANCE;
        setProcessLED("MODE_MAINTENANCE");
        DEBUG_SERIAL.println("MODE_MAINTENANCE_SUCCESS");
        logSystemEvent("System mode set to MAINTENANCE", 0, "MODE");
    }
    else if (command == "GET_STATUS") {
        publishSystemStatus();
        publishSensorData();
        publishCycleStatus();
    }
    else if (command == "RESET") {
        resetSystem();
        DEBUG_SERIAL.println("RESET_SUCCESS");
    }
    else if (command == "PING") {
        DEBUG_SERIAL.println("PONG");
    }
    else if (command == "CLEANING_START") {
        if (!cleaningInProgress) {
            cleaningInProgress = true;
            cleaningStartTime = millis();
            systemStatus.cleaning_sequence_count++;
            startCleaningSequence();
            setProcessLED("CLEANING_START");
            DEBUG_SERIAL.println("CLEANING_START_SUCCESS");
        }
    }
    else if (command == "CLEANING_STOP") {
        if (cleaningInProgress) {
            stopCleaningSequence();
            setProcessLED("SYSTEM_READY");
            DEBUG_SERIAL.println("CLEANING_STOP_SUCCESS");
        }
    }
    else if (command == "CYCLE_START") {
        progressiveCycle.autoAdvance = true;
        initializeProgressiveCycle();
        setProcessLED("CYCLE_INITIAL");
        DEBUG_SERIAL.println("CYCLE_START_SUCCESS");
    }
    else if (command == "CYCLE_STOP") {
        progressiveCycle.autoAdvance = false;
        setProcessLED("SYSTEM_STANDBY");
        DEBUG_SERIAL.println("CYCLE_STOP_SUCCESS");
    }
    else if (command == "CYCLE_NEXT") {
        advanceToNextCycle();
        DEBUG_SERIAL.println("CYCLE_NEXT_SUCCESS");
    }
    else if (command == "LED3_RED") {
        setRGBLED3(255, 0, 0);
        DEBUG_SERIAL.println("LED3_RED_SUCCESS");
    }
    else if (command == "LED3_GREEN") {
        setRGBLED3(0, 255, 0);
        DEBUG_SERIAL.println("LED3_GREEN_SUCCESS");
    }
    else if (command == "LED3_BLUE") {
        setRGBLED3(0, 0, 255);
        DEBUG_SERIAL.println("LED3_BLUE_SUCCESS");
    }
    else if (command == "LED4_RED") {
        setRGBLED4(255, 0, 0);
        DEBUG_SERIAL.println("LED4_RED_SUCCESS");
    }
    else if (command == "LED4_GREEN") {
        setRGBLED4(0, 255, 0);
        DEBUG_SERIAL.println("LED4_GREEN_SUCCESS");
    }
    else if (command == "LED4_BLUE") {
        setRGBLED4(0, 0, 255);
        DEBUG_SERIAL.println("LED4_BLUE_SUCCESS");
    }
    else if (command == "LEDS_OFF") {
        setRGBLED3(0, 0, 0);
        setRGBLED4(0, 0, 0);
        DEBUG_SERIAL.println("LEDS_OFF_SUCCESS");
    }
    else if (command == "GET_EVENTS") {
        publishEventLog();
    }
    else if (command == "GET_DIAGNOSTICS") {
        publishDiagnosticData();
    }
    else if (command == "CALIBRATE_SENSORS") {
        calibrateSensors();
        DEBUG_SERIAL.println("CALIBRATION_STARTED");
    }
    else if (command == "SERVO_OPEN") {
        systemStatus.servo_manual_override = true;
        setServoWithLED(SERVO_OPEN_ANGLE);
        DEBUG_SERIAL.println("SERVO_OPEN_SUCCESS");
    }
    else if (command == "SERVO_CLOSE") {
        systemStatus.servo_manual_override = true;
        setServoWithLED(SERVO_CLOSED_ANGLE);
        DEBUG_SERIAL.println("SERVO_CLOSE_SUCCESS");
    }
    else {
        // Check for predictive commands
        if (command == "GET_PREDICTION") {
            char predMsg[150];
            snprintf(predMsg, sizeof(predMsg),
                     "PREDICTION: Current=%.1f, Predicted=%.1f, Trend=%.2f, Confidence=%.2f, Median=%.1f",
                     sensorData.turbidity,
                     turbidityPredictor.predictedTurbidity,
                     turbidityPredictor.trendSlope,
                     turbidityPredictor.confidence,
                     turbidityPredictor.getMedian());
            DEBUG_SERIAL.println(predMsg);
        }
        else if (command == "PREDICTIVE_ON") {
            systemStatus.system_mode = AUTOMATIC;
            setProcessLED("MODE_AUTO");
            DEBUG_SERIAL.println("PREDICTIVE_MODE_ENABLED");
            logSystemEvent("Predictive control mode enabled", 0, "PREDICT");
        }
        else if (command == "PREDICTIVE_OFF") {
            DEBUG_SERIAL.println("PREDICTIVE_MODE_DISABLED");
            logSystemEvent("Predictive control mode disabled", 0, "PREDICT");
        }
        else if (command == "RESET_PREDICTOR") {
            turbidityPredictor.reset();
            DEBUG_SERIAL.println("PREDICTOR_RESET");
            logSystemEvent("Turbidity predictor reset", 0, "PREDICT");
        }
        else if (command == "SCHEDULE_CLEANING") {
            schedulePreventiveAction();
            DEBUG_SERIAL.println("CLEANING_SCHEDULED");
        }
        else if (command.startsWith("PIN_")) {
            // Handle pin commands
            if (command.startsWith("PIN_LIST")) {
                listAllPins();
                DEBUG_SERIAL.println("PIN_LIST_SUCCESS");
            }
            else if (command.startsWith("PIN_INFO ")) {
                String pinName = command.substring(9);
                getPinInfo(pinName);
                DEBUG_SERIAL.println("PIN_INFO_SUCCESS");
            }
            else if (command.startsWith("PIN_SET ")) {
                // Format: PIN_SET <name> <state> [value]
                int firstSpace = command.indexOf(' ');
                int secondSpace = command.indexOf(' ', firstSpace + 1);
                int thirdSpace = command.indexOf(' ', secondSpace + 1);
                
                if (secondSpace > 0) {
                    String pinName = command.substring(firstSpace + 1, secondSpace);
                    String stateStr = command.substring(secondSpace + 1, thirdSpace > 0 ? thirdSpace : command.length());
                    bool state = (stateStr == "ON" || stateStr == "1" || stateStr == "true");
                    
                    if (thirdSpace > 0) {
                        int value = command.substring(thirdSpace + 1).toInt();
                        setPinByName(pinName, state, value);
                    } else {
                        setPinByName(pinName, state);
                    }
                    DEBUG_SERIAL.println("PIN_SET_SUCCESS");
                }
            }
        }
        else if (command == "BRIDGE_LIST") {
            // List available Bridge functions
            DEBUG_SERIAL.println("BRIDGE_FUNCTIONS: set_pin_by_name");
        }
        else {
            DEBUG_SERIAL.println("CMD_UNKNOWN:" + command);
            logSystemEvent("Unknown command received: " + command, 1, "COMM");
        }
    }
}

void processJSONCommand(const String& command) {
    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, command);
    
    if (error) {
        DEBUG_SERIAL.print("JSON error: ");
        DEBUG_SERIAL.println(error.c_str());
        return;
    }
    
    String action = doc["action"];
    String device = doc["device"];
    
    if (action == "mcu_restart") {
        restartMCU();
    }
    else if (action == "sequence_check") {
        bool ok = performSequenceCheck();
        DEBUG_SERIAL.println(ok ? "CMD_ACK:SEQUENCE_CHECK_OK" : "CMD_ACK:SEQUENCE_CHECK_FAIL");
    }
    else if (action == "sequence") {
        String sequenceCommand = doc["command"] | "";
        if (sequenceCommand == "start") {
            alpineContinuousMonitoring = true;
            startSequence();
        }
        else if (sequenceCommand == "stop") {
            alpineContinuousMonitoring = true;
            resetSequence();
        }
        else if (sequenceCommand == "pause") pauseSequence();
        else if (sequenceCommand == "resume") resumeSequence();
        else {
            DEBUG_SERIAL.println("SEQUENCE_COMMAND_INVALID");
            return;
        }
        DEBUG_SERIAL.println("SEQUENCE_COMMAND_SUCCESS:" + sequenceCommand);
    }
    else if (action == "actuator_snapshot") {
        // Linux-side display/simulation snapshots must never steal physical
        // output ownership from the essential MCU continuous Alpine cycle.
        // Stop the sequence explicitly before applying a manual snapshot.
        if (systemStatus.sequence_active && alpineContinuousMonitoring) {
            DEBUG_SERIAL.println("ACTUATOR_SNAPSHOT_IGNORED:CONTINUOUS_SEQUENCE_ACTIVE");
            return;
        }
        bool motor1 = doc["motor1"] | false;
        bool motor2 = doc["motor2"] | false;
        bool motor3 = doc["motor3"] | false;
        bool solenoid1 = doc["solenoid1"] | false;
        bool solenoid2 = doc["solenoid2"] | false;
        bool servo = doc["servo"] | false;
        int servoAngle = constrain(doc["servo_angle"] | (servo ? SERVO_OPEN_ANGLE : SERVO_CLOSED_ANGLE), 0, 180);

        // Apply a complete step atomically under the MCU loop owner. Pumps are
        // stopped before valve movement and started only after the flow path is
        // positioned, replacing six competing RouterBridge RPC calls with one.
        if (!motor1) setPinByName("MOTOR1", false);
        if (!motor2) setPinByName("MOTOR2", false);
        if (!motor3) setPinByName("MOTOR3", false);
        if (!solenoid1) setPinByName("SOLENOID1", false);
        if (!solenoid2) setPinByName("SOLENOID2", false);
        if (!servo) setPinByName("SERVO", false);
        if (servo) {
            setPinByName("SERVO", true);
            setServoAngle(servoAngle);
        }
        if (solenoid1) setPinByName("SOLENOID1", true);
        if (solenoid2) setPinByName("SOLENOID2", true);
        if (motor1) setPinByName("MOTOR1", true);
        if (motor2) setPinByName("MOTOR2", true);
        if (motor3) setPinByName("MOTOR3", true);
        DEBUG_SERIAL.println("ACTUATOR_SNAPSHOT_SUCCESS");
    }
    else if (action == "wifi_status") {
        const char* status = doc["status"] | "idle";
        const char* ssid = doc["ssid"] | "";
        setWifiStatus(String(status), String(ssid));
    }
    else if (action == "set_parameter") {
        // Handle parameter setting
        if (doc.containsKey("turbidity_trigger")) {
            TURBIDITY_TRIGGER = doc["turbidity_trigger"];
            logSystemEvent("Turbidity trigger set to: " + String(TURBIDITY_TRIGGER), 0, "CONFIG");
        }
        if (doc.containsKey("tank_high_threshold")) {
            TANK_HIGH_THRESHOLD_PERCENT = doc["tank_high_threshold"];
            logSystemEvent("Tank high threshold set to: " + String(TANK_HIGH_THRESHOLD_PERCENT), 0, "CONFIG");
        }
        if (doc.containsKey("tank_low_threshold")) {
            TANK_LOW_THRESHOLD_PERCENT = doc["tank_low_threshold"];
            logSystemEvent("Tank low threshold set to: " + String(TANK_LOW_THRESHOLD_PERCENT), 0, "CONFIG");
        }
    }
    else if (action == "get_status") {
        publishSystemStatus();
        publishSensorData();
        publishCycleStatus();
        listAllPins();  // Include pin list in status
    }
    else if (action == "control") {
        bool state = doc["state"];
        int value = doc.containsKey("value") ? doc["value"].as<int>() : -1;
        setPinByName(device, state, value);
    }
    else if (action == "servo_angle") {
        int angle = doc["angle"];
        setServoAngle(angle);
        logSystemEvent("Servo angle set to " + String(angle) + " degrees", 0, "SERVO");
    }
    else if (action == "get_pin_info") {
        getPinInfo(device);
    }
    else if (action == "list_pins") {
        listAllPins();
    }
}

// Publishing Functions
void publishSensorData() {
    String bridgePayload = "SENSOR_DATA:";
    bridgePayload += String(sensorData.flow_rate, 2) + ",";
    bridgePayload += String(sensorData.temperature, 1) + ",";
    bridgePayload += String(sensorData.conductivity, 1) + ",";
    bridgePayload += String(sensorData.turbidity, 1) + ",";
    bridgePayload += String(sensorData.tds, 1) + ",";
    bridgePayload += String(sensorData.water_level) + ",";
    bridgePayload += String(sensorData.flow_volume, 1) + ",";
    bridgePayload += String(sensorData.quality_score, 2);
    Bridge.notify("on_mcu_line", bridgePayload);

    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("SENSOR_DATA:");
    DEBUG_SERIAL.print(sensorData.flow_rate, 2);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.temperature, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.conductivity, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.turbidity, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.tds, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.water_level);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.flow_volume, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sensorData.quality_score, 2);
    DEBUG_SERIAL.println();
}

void publishWaterQualityDiagnostics() {
    String payload = "WATER_QUALITY_DIAGNOSTICS:";
    payload += String(waterQualityDiagnostics.anomalyScore, 3) + ",";
    payload += String(waterQualityDiagnostics.turbidityZ, 2) + ",";
    payload += String(waterQualityDiagnostics.conductivityZ, 2) + ",";
    payload += String(waterQualityDiagnostics.temperatureZ, 2) + ",";
    payload += String(waterQualityDiagnostics.flowZ, 2) + ",";
    payload += String(waterQualityDiagnostics.validityMask) + ",";
    payload += waterQualityDiagnostics.baselineReady ? "READY" : "LEARNING";
    Bridge.notify("on_mcu_line", payload);

    if (DEBUG_SERIAL && DEBUG_SERIAL.availableForWrite()) {
        DEBUG_SERIAL.println(payload);
    }
}

void publishSystemStatus() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("SYSTEM_STATUS:");
    DEBUG_SERIAL.print(systemStatus.emergency_state ? "EMERGENCY" : "NORMAL");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.system_mode);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.sequence_active ? "ACTIVE" : "IDLE");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.current_priority);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.loop_time_ms);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.cleaning_sequence_count);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(cleaningInProgress ? "CLEANING" : "IDLE");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.system_efficiency, 2);
    DEBUG_SERIAL.println();
}

void publishSequenceStatus(bool cleaningActive, int sequenceCount) {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("SEQUENCE_STATUS:");
    DEBUG_SERIAL.print(cleaningActive ? "ACTIVE" : "INACTIVE");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(sequenceCount);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(millis() - cleaningStartTime);
    DEBUG_SERIAL.println();
}

void publishEventLog() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.println("EVENT_LOG_START");
    for (int i = 0; i < min(EVENT_HISTORY_SIZE, eventIndex); i++) {
        int idx = (eventIndex - i - 1 + EVENT_HISTORY_SIZE) % EVENT_HISTORY_SIZE;
        DEBUG_SERIAL.print(eventHistory[idx].timestamp);
        DEBUG_SERIAL.print(",");
        DEBUG_SERIAL.print(eventHistory[idx].eventType);
        DEBUG_SERIAL.print(",");
        DEBUG_SERIAL.print(eventHistory[idx].source);
        DEBUG_SERIAL.print(",");
        DEBUG_SERIAL.println(eventHistory[idx].message);
    }
    DEBUG_SERIAL.println("EVENT_LOG_END");
}

void publishDiagnosticData() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("DIAGNOSTICS:");
    DEBUG_SERIAL.print(systemStatus.uptime);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.error_count);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.last_error);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(freeMemory());
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(progressiveCycle.cycleIterations);
    DEBUG_SERIAL.println();
}

void publishProcessSupervisorStatus() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;

    DEBUG_SERIAL.print("PROCESS_SUPERVISOR:");
    DEBUG_SERIAL.print(MCU_SERIAL_NUMBER);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.sensor_stream_stale ? "STALE" : "LIVE");
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.quality_band);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.action);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.conductivity_c25, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.tds_estimated, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.turbidity_predicted, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(processState.conductivity_slope_per_min, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.motor1_running ? 1 : 0);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.motor2_running ? 1 : 0);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.motor3_running ? 1 : 0);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.solenoid1_status ? 1 : 0);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(systemStatus.solenoid2_status ? 1 : 0);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.println(millis());
}

void updateGreywaterProcessSupervisor() {
    static unsigned long lastSupervisorRun = 0;
    static float lastConductivityC25 = 0.0;
    static unsigned long lastConductivityAt = 0;
    unsigned long now = millis();

    if (now - processState.last_heartbeat_ms >= 500) {
        processState.last_heartbeat_ms = now;
        processState.heartbeat_on = !processState.heartbeat_on;
        if (!systemStatus.emergency_state && !sequenceCheckRunning && wifiPairingStatus != "PAIRING" && wifiPairingStatus != "CONNECTING") {
            digitalWrite(LED_BUILTIN, processState.heartbeat_on ? HIGH : LOW);
        }
    }

    if (now - lastSupervisorRun < PROCESS_SUPERVISOR_INTERVAL) {
        return;
    }
    lastSupervisorRun = now;

    processState.sensor_stream_stale = (processState.last_sensor_payload_ms == 0 || (now - processState.last_sensor_payload_ms) > SENSOR_TIMEOUT_MS);
    processState.conductivity_c25 = sensorData.conductivity;
    processState.tds_estimated = processState.conductivity_c25 * TDS_CONVERSION_FACTOR;
    processState.turbidity_predicted = predictTurbidityWithFlow(sensorData.flow_rate, sensorData.turbidity);

    if (lastConductivityAt > 0 && now > lastConductivityAt) {
        float minutes = (now - lastConductivityAt) / 60000.0f;
        if (minutes > 0.0) {
            processState.conductivity_slope_per_min = (processState.conductivity_c25 - lastConductivityC25) / minutes;
        }
    }
    lastConductivityC25 = processState.conductivity_c25;
    lastConductivityAt = now;

    if (!sensorInputsEnabled()) {
        processState.quality_band = "monitoring_no_sensors";
        processState.action = "MONITORING";
        return;
    }

    bool temperaturePresent = sensorChannelValid(0x02);
    bool conductivityPresent = sensorChannelValid(0x04);
    bool turbidityPresent = sensorChannelValid(0x08);
    bool tempSafe = !temperaturePresent ||
                    (sensorData.temperature >= TEMP_MIN && sensorData.temperature <= TEMP_MAX);
    bool phSafe = sensorData.ph_level >= PH_MIN_SAFE && sensorData.ph_level <= PH_MAX_SAFE;
    bool levelPresent = sensorChannelValid(0x20);
    bool levelSafe = !levelPresent || sensorData.water_level > 15;
    bool turbidityWatch = turbidityPresent &&
                          (sensorData.turbidity > TURBIDITY_TOW_TRIGGER ||
                           processState.turbidity_predicted > TURBIDITY_TOW_TRIGGER);
    bool turbidityCritical = turbidityPresent &&
                             (sensorData.turbidity > TURBIDITY_CRITICAL_TRIGGER ||
                              processState.turbidity_predicted > TURBIDITY_CRITICAL_TRIGGER);
    bool conductivityRising = conductivityPresent &&
                              processState.conductivity_slope_per_min > CONDUCTIVITY_SLOPE_LIMIT;
    bool conductivityHigh = conductivityPresent && processState.conductivity_c25 > 750.0;
    bool lowProcessLevel = levelPresent &&
                           sensorData.water_level <= (TANK_LOW_THRESHOLD_PERCENT + 5.0);

    if (!levelSafe) {
        processState.quality_band = "critical_low_level";
        processState.action = "SHUTDOWN_LOW_LEVEL";
    } else if (!tempSafe || !phSafe ||
               (temperaturePresent && sensorData.temperature > 55.0)) {
        processState.quality_band = "divert";
        processState.action = "DIVERT_UNSAFE_TEMP_PH";
    } else if (turbidityCritical) {
        processState.quality_band = "critical_turbidity";
        processState.action = "HIGH_TURBIDITY_MOTOR1_ALERT";
    } else if (turbidityWatch && systemStatus.system_mode == AUTOMATIC) {
        processState.quality_band = "pretreat";
        processState.action = "PRETREAT_TURBIDITY";
    } else if (conductivityRising || conductivityHigh) {
        processState.quality_band = "conductivity_watch";
        processState.action = conductivityRising ? "REDUCE_INFLOW_COND_SLOPE" : "FILTER_HIGH_CONDUCTIVITY";
    } else {
        processState.quality_band = processState.sensor_stream_stale ? "stale_monitoring" : "normal";
        processState.action = processState.sensor_stream_stale ? "MONITORING_NO_NEW_PAYLOAD" : "MONITORING";
        processState.quality_ok = true;
        if (!systemStatus.sequence_active && !cleaningInProgress) setProcessLED("SYSTEM_READY");
    }

    if (now - processState.last_process_publish_ms >= PROCESS_PUBLISH_INTERVAL) {
        processState.last_process_publish_ms = now;
        publishProcessSupervisorStatus();
    }
}

// Pin Control Functions
void setPinByName(const String& name, bool state, int value) {
    int idx = findPinIndex(name.c_str());
    if (idx < 0) {
        DEBUG_SERIAL.print("Unknown pin - ");
        DEBUG_SERIAL.println(name);
        return;
    }
    
    const PinEntry& pin = kPins[idx];

    // Direct pin commands are manual ownership requests. AUTO must be selected
    // explicitly before predictive/progressive controllers can write again.
    if (name == "MOTOR1") systemStatus.motor1_manual_override = true;
    else if (name == "MOTOR2") systemStatus.motor2_manual_override = true;
    else if (name == "MOTOR3") systemStatus.motor3_manual_override = true;
    else if (name == "SOLENOID1") systemStatus.solenoid1_manual_override = true;
    else if (name == "SOLENOID2") systemStatus.solenoid2_manual_override = true;
    else if (name == "SERVO") systemStatus.servo_manual_override = true;
    
    // Handle different pin types
    if (strcmp(pin.type, "SERVO") == 0) {
        if (value >= 0) {
            setServoAngle(value);
        } else {
            setServoState(state);
        }
    } 
    else if (strcmp(pin.type, "RGB") == 0) {
        // For RGB pins, value could be PWM intensity (0-255)
        int intensity = state ? (value >= 0 ? value : 255) : 0;
        
        if (strcmp(pin.name, "LED3_R") == 0) setRGBLED3(intensity, 0, 0);
        else if (strcmp(pin.name, "LED3_G") == 0) setRGBLED3(0, intensity, 0);
        else if (strcmp(pin.name, "LED3_B") == 0) setRGBLED3(0, 0, intensity);
        else if (strcmp(pin.name, "LED4_R") == 0) setRGBLED4(intensity, 0, 0);
        else if (strcmp(pin.name, "LED4_G") == 0) setRGBLED4(0, intensity, 0);
        else if (strcmp(pin.name, "LED4_B") == 0) setRGBLED4(0, 0, intensity);
    } 
    else if (strcmp(pin.type, "MOTOR") == 0) {
        // Motor control with LED feedback
        if (strcmp(pin.name, "MOTOR1") == 0) {
            setMotorWithLED(MOTOR1_PIN, "MOTOR1", state);
        } else if (strcmp(pin.name, "MOTOR2") == 0) {
            setMotorWithLED(MOTOR2_PIN, "MOTOR2", state);
        } else if (strcmp(pin.name, "MOTOR3") == 0) {
            setMotorWithLED(MOTOR3_PIN, "MOTOR3", state);
        } else {
            bool hwState = pin.activeLow ? !state : state;
            digitalWrite(pin.pin, hwState ? HIGH : LOW);
        }
    }
    else {
        // Standard digital output pins
        bool hwState = pin.activeLow ? !state : state;
        digitalWrite(pin.pin, hwState ? HIGH : LOW);
    }
    
    // Update logical state
    updateLogicalState(pin.name, state);
    
    // Update system status
    updateSystemStatusFromPin(name, state);
    
    DEBUG_SERIAL.print("Pin ");
    DEBUG_SERIAL.print(name);
    DEBUG_SERIAL.print(" -> logical=");
    DEBUG_SERIAL.print(state ? "ON" : "OFF");
    if (value >= 0) {
        DEBUG_SERIAL.print(" value=");
        DEBUG_SERIAL.print(value);
    }
    DEBUG_SERIAL.println();
}

void checkSerialConnection() {
    static unsigned long lastPingTime = 0;
    static int failedPings = 0;
    if (millis() - lastPingTime >= PING_INTERVAL) {
        if (DEBUG_SERIAL && DEBUG_SERIAL.availableForWrite()) {
            DEBUG_SERIAL.println("PING");
            lastPingTime = millis();
            failedPings = 0;
        } else {
            failedPings++;
            if (failedPings >= 3) {
                debugLog(2, "Serial connection may be unstable");
                // Do not attempt to restart; just log
            }
        }
    }
}

void updateSystemStatusFromPin(const String& name, bool state) {
    if (name == "MOTOR1") {
        systemStatus.motor1_running = state;
        systemStatus.motor1_manual_override = true;
        if (state) motor1StartTime = millis();
    } else if (name == "MOTOR2") {
        systemStatus.motor2_running = state;
        systemStatus.motor2_manual_override = true;
        if (state) motor2StartTime = millis();
    } else if (name == "MOTOR3") {
        systemStatus.motor3_running = state;
        systemStatus.motor3_manual_override = true;
        if (state) motor3StartTime = millis();
    } else if (name == "SOLENOID1") {
        systemStatus.solenoid1_status = state;
        systemStatus.solenoid1_manual_override = true;
    } else if (name == "SOLENOID2") {
        systemStatus.solenoid2_status = state;
        systemStatus.solenoid2_manual_override = true;
    } else if (name == "SERVO") {
        systemStatus.servo_manual_override = true;
        setServoState(state);
    }
}

// Sensor Reading Functions
void flowPulseCounter() {
    static unsigned long lastInterruptTime = 0;
    unsigned long interruptTime = millis();

    if (interruptTime - lastInterruptTime > 10) {
        pulseCount++;
    }
    lastInterruptTime = interruptTime;
}

int robustAnalogRead(uint8_t pin) {
    const uint8_t sampleCount = 7;
    int samples[sampleCount];
    for (uint8_t i = 0; i < sampleCount; ++i) {
        samples[i] = analogRead(pin);
        delay(2);
    }
    for (uint8_t i = 1; i < sampleCount; ++i) {
        int value = samples[i];
        int j = i - 1;
        while (j >= 0 && samples[j] > value) {
            samples[j + 1] = samples[j];
            --j;
        }
        samples[j + 1] = value;
    }
    return samples[sampleCount / 2];
}

float updateAdaptiveBaseline(AdaptiveBaseline &baseline, float value) {
    if (isnan_custom(value)) return 0.0f;
    if (baseline.samples == 0) {
        baseline.mean = value;
        baseline.variance = 1.0f;
        baseline.samples = 1;
        return 0.0f;
    }

    float sigma = sqrt(max(baseline.variance, 0.0001f));
    float z = (value - baseline.mean) / sigma;
    bool learning = baseline.samples < BASELINE_MIN_SAMPLES;
    // Do not teach the baseline with large excursions after warm-up.
    if (learning || fabs(z) <= 3.5f) {
        float delta = value - baseline.mean;
        baseline.mean += BASELINE_ALPHA * delta;
        baseline.variance = (1.0f - BASELINE_ALPHA) *
                            (baseline.variance + BASELINE_ALPHA * delta * delta);
        if (baseline.samples < 0xFFFFFFFFUL) baseline.samples++;
    }
    return z;
}

void updateWaterQualityDiagnostics() {
    uint8_t mask = 0;
    if (!isnan_custom(sensorData.flow_rate) && sensorData.flow_rate >= 0.0f && sensorData.flow_rate <= 30.0f) mask |= 0x01;
    if (!isnan_custom(sensorData.temperature) && sensorData.temperature >= -10.0f && sensorData.temperature <= 100.0f) mask |= 0x02;
    if (!isnan_custom(sensorData.conductivity) && sensorData.conductivity >= 0.0f && sensorData.conductivity <= 5000.0f) mask |= 0x04;
    if (!isnan_custom(sensorData.turbidity) && sensorData.turbidity >= TURBIDITY_MIN && sensorData.turbidity <= 1000.0f) mask |= 0x08;
    if (!isnan_custom(sensorData.tds) && sensorData.tds >= 0.0f && sensorData.tds <= 5000.0f) mask |= 0x10;
    if (sensorData.water_level >= 0 && sensorData.water_level <= 100) mask |= 0x20;
    waterQualityDiagnostics.validityMask = mask;

    // Learn only during stable, non-emergency operation. TDS is intentionally
    // excluded because it is derived from conductivity in this firmware.
    if (mask == 0x3F && !systemStatus.emergency_state && !cleaningInProgress) {
        waterQualityDiagnostics.turbidityZ = updateAdaptiveBaseline(qualityBaselines[0], sensorData.turbidity);
        waterQualityDiagnostics.conductivityZ = updateAdaptiveBaseline(qualityBaselines[1], sensorData.conductivity);
        waterQualityDiagnostics.temperatureZ = updateAdaptiveBaseline(qualityBaselines[2], sensorData.temperature);
        waterQualityDiagnostics.flowZ = updateAdaptiveBaseline(qualityBaselines[3], sensorData.flow_rate);
    }

    waterQualityDiagnostics.baselineReady =
        qualityBaselines[0].samples >= BASELINE_MIN_SAMPLES &&
        qualityBaselines[1].samples >= BASELINE_MIN_SAMPLES &&
        qualityBaselines[2].samples >= BASELINE_MIN_SAMPLES &&
        qualityBaselines[3].samples >= BASELINE_MIN_SAMPLES;

    if (waterQualityDiagnostics.baselineReady) {
        float weighted = 0.35f * fabs(waterQualityDiagnostics.turbidityZ) +
                         0.30f * fabs(waterQualityDiagnostics.conductivityZ) +
                         0.15f * fabs(waterQualityDiagnostics.temperatureZ) +
                         0.20f * fabs(waterQualityDiagnostics.flowZ);
        waterQualityDiagnostics.anomalyScore = constrain(weighted / 3.5f, 0.0f, 1.0f);
    } else {
        waterQualityDiagnostics.anomalyScore = 0.0f;
    }
}

float readFlowSensor() {
    static unsigned long lastPulseTime = 0;
    static float flowEMA = 0;
    const float alpha = 0.2;
    
    if (lastPulseTime == 0) {
        lastPulseTime = millis();
        return 0.0;
    }
    
    noInterrupts();
    uint16_t pulses = pulseCount;
    pulseCount = 0;
    interrupts();
    
    unsigned long currentTime = millis();
    unsigned long elapsed = currentTime - lastPulseTime;
    
    // Prevent division by zero and handle overflow
    if (elapsed == 0 || elapsed > 60000) {
        lastPulseTime = currentTime;
        return flowEMA; // Return last known good value
    }
    
    float flowRate = (pulses / FLOW_CALIBRATION) * (60000.0 / elapsed);
    lastPulseTime = currentTime;
    
    // Validate flow rate
    if (flowRate < 0 || flowRate > 30.0 || isnan_custom(flowRate)) {
        debugLog(1, "Flow sensor out of range: " + String(flowRate, 2) + " L/min");
        return flowEMA; // Return last good value instead of NAN
    }
    
    // Exponential moving average
    if (isnan_custom(flowEMA) || flowEMA == 0) {
        flowEMA = flowRate;
    } else {
        flowEMA = (alpha * flowRate) + ((1 - alpha) * flowEMA);
    }
    
    return flowEMA;
}

float readTemperatureSensor() {
    // An unconnected analogue input can float through a plausible temperature
    // range. Qualify the channel with several physically stable samples before
    // allowing it to participate in monitoring or emergency decisions.
    static int lastRawValue = -1;
    static uint8_t stableSamples = 0;
    static bool sensorPresent = false;
    int rawValue = robustAnalogRead(TEMP_SENSOR_PIN);
    
    // Check for sensor disconnection
    if (rawValue <= 10 || rawValue >= 1010) {
        debugLog(2, "Temperature sensor disconnected? Raw: " + String(rawValue));
        lastRawValue = rawValue;
        stableSamples = 0;
        sensorPresent = false;
        return NAN;
    }

    if (lastRawValue >= 0) {
        int rawDelta = abs(rawValue - lastRawValue);
        if (rawDelta <= 4) {
            if (stableSamples < 8) stableSamples++;
            if (stableSamples >= 5) sensorPresent = true;
        } else {
            stableSamples = 0;
            // Water temperature cannot move several degrees between one-second
            // samples. Treat that behaviour as a floating/disconnected input.
            if (rawDelta > 8) sensorPresent = false;
        }
    }
    lastRawValue = rawValue;
    if (!sensorPresent) return NAN;
    
    float voltage = rawValue * (3.3 / 1023.0);
    float tempC = voltage * 100.0;
    
    if (tempC < -10.0 || tempC > 100.0) {
        debugLog(1, "Temp sensor out of range: " + String(tempC, 2) + "°C");
        return NAN;
    }
    
    tempC = (tempC * TEMPERATURE_SCALE) + TEMPERATURE_OFFSET_C;
    return tempC;
}

float readConductivitySensor() {
    int rawValue = robustAnalogRead(COND_SENSOR_PIN);
    float voltage = rawValue * (3.3 / 1023.0);
    float conductivity = (voltage * 2000.0 * CONDUCTIVITY_SCALE) + CONDUCTIVITY_OFFSET_US_CM;
    
    if (conductivity < 0 || conductivity > 5000.0) {
        debugLog(1, "Cond sensor out of range: " + String(conductivity, 2) + " µS/cm");
        return NAN;
    }
    
    return conductivity;
}

float conductivityCompensatedTo25C(float conductivity, float temperature) {
    if (isnan_custom(conductivity)) return NAN;
    if (isnan_custom(temperature)) return conductivity;
    float coefficient = 1.0 + TEMP_COEFFICIENT * (temperature - 25.0);
    if (coefficient <= 0.05) return conductivity;
    return conductivity / coefficient;
}

float readTurbiditySensor() {
    int rawValue = robustAnalogRead(TURB_SENSOR_PIN);
    
    if (rawValue <= 10 || rawValue >= 1010) {
        debugLog(2, "Turbidity sensor disconnected? Raw: " + String(rawValue));
        return NAN;
    }
    
    float voltage = rawValue * (3.3 / 1023.0);
    float turbidity = (-1120.4 * sq(voltage) + 5742.3 * voltage - 4352.9) *
                      TURBIDITY_SCALE + TURBIDITY_OFFSET_NTU;

    static RunningMedian turbidityMedian = RunningMedian(7);
    turbidityMedian.add(turbidity);
    float smoothed = turbidityMedian.getMedian();
    
    if (smoothed < TURBIDITY_MIN || smoothed > TURBIDITY_MAX) {
        debugLog(2, "Turbidity out of range: " + String(smoothed, 2) + " NTU");
        return NAN;
    }
    
    return smoothed;
}

float readTdsSensor() {
    if (!isnan_custom(sensorData.conductivity)) {
        return sensorData.conductivity * TDS_CONVERSION_FACTOR;
    }

    static int analogBuffer[SCOUNT];
    static int analogBufferIndex = 0;
    
    analogBuffer[analogBufferIndex] = analogRead(TURB_SENSOR_PIN);
    analogBufferIndex = (analogBufferIndex + 1) % SCOUNT;
    
    int sum = 0;
    for (int i = 0; i < SCOUNT; i++) {
        sum += analogBuffer[i];
    }
    int avgRaw = sum / SCOUNT;
    
    float voltage = avgRaw * (3.3 / 1023.0);
    float compensationCoeff = 1.0 + 0.02 * (sensorData.temperature - 25.0);
    float compensatedVoltage = voltage / compensationCoeff;
    
    float tdsValue = (133.42 * pow(compensatedVoltage, 3) - 
                    255.86 * sq(compensatedVoltage) + 
                    857.39 * compensatedVoltage) * 0.5;
    
    if (tdsValue < 0 || tdsValue > 2000.0) {
        debugLog(1, "TDS out of range: " + String(tdsValue, 2) + " ppm");
        return NAN;
    }
    
    return tdsValue;
}

int readWaterLevelSensor() {
    // Like the temperature input, an open level input can float through a
    // believable percentage. Require several stable raw samples before this
    // optional channel can influence priority or emergency handling.
    static int lastRawValue = -1;
    static uint8_t stableSamples = 0;
    static bool sensorPresent = false;
    int medianRaw = robustAnalogRead(LEVEL_SENSOR_PIN);
    if (medianRaw <= 10 || medianRaw >= 1010) {
        lastRawValue = medianRaw;
        stableSamples = 0;
        sensorPresent = false;
        return -1;
    }

    if (lastRawValue >= 0) {
        int rawDelta = abs(medianRaw - lastRawValue);
        if (rawDelta <= 8) {
            if (stableSamples < 8) stableSamples++;
            if (stableSamples >= 5) sensorPresent = true;
        } else {
            stableSamples = 0;
            if (rawDelta > 15) sensorPresent = false;
        }
    }
    lastRawValue = medianRaw;
    if (!sensorPresent) return -1;

    int level = map(medianRaw, 0, 1023, 0, 100);
    level = constrain(level, 0, 100);
    
    return level;
}

void readAllSensors() {
    sensorData.flow_rate = readFlowSensor();
    sensorData.temperature = readTemperatureSensor();
    sensorData.conductivity = readConductivitySensor();
    processState.conductivity_c25 = conductivityCompensatedTo25C(sensorData.conductivity, sensorData.temperature);
    if (!isnan_custom(processState.conductivity_c25)) {
        sensorData.conductivity = processState.conductivity_c25;
    }
    sensorData.turbidity = readTurbiditySensor();
    sensorData.tds = readTdsSensor();
    sensorData.water_level = readWaterLevelSensor();
    // A closed/LOW float contact means the source tank is too low to pump.
    // The analogue level estimate is retained for volume targeting.
    floatTankLow = (digitalRead(FLOAT_SWITCH_PIN) == LOW);
    sensorData.timestamp = millis();
    sensorData.quality_score = calculateWaterQualityScore();
    processState.last_sensor_payload_ms = sensorData.timestamp;
    processState.tds_estimated = processState.conductivity_c25 * TDS_CONVERSION_FACTOR;
    updateDedicatedStatusLEDs();
    
    updateSensorState(flowState, sensorData.flow_rate, millis(), 0.5);
    updateSensorState(tempState, sensorData.temperature, millis(), 0.5);
    updateSensorState(condState, sensorData.conductivity, millis(), 10.0);
    updateSensorState(turbState, sensorData.turbidity, millis(), 5.0);
    updateSensorState(tdsState, sensorData.tds, millis(), 10.0);
    updateSensorState(levelState, sensorData.water_level, millis(), 2.0);
    updateWaterQualityDiagnostics();
}

void updateSensorState(SensorState &state, float newValue, unsigned long currentTime, float changeThreshold) {
    if (isnan_custom(newValue)) return;
    bool hadInitialReading = state.hasInitialReading;
    if (hadInitialReading && state.lastReadTime > 0) {
        float timeDelta = (currentTime - state.lastReadTime) / 1000.0f;
        if (timeDelta > 0) {
            state.changeRate = (newValue - state.value) / timeDelta;
        }
    } else {
        state.hasInitialReading = true;
        state.minValue = newValue;
        state.maxValue = newValue;
        state.averageValue = newValue;
    }
    
    state.value = newValue;
    state.lastReadTime = currentTime;
    
    // Update min/max values
    if (hadInitialReading && newValue < state.minValue) state.minValue = newValue;
    if (hadInitialReading && newValue > state.maxValue) state.maxValue = newValue;
    if (hadInitialReading) state.averageValue = 0.95f * state.averageValue + 0.05f * newValue;
}

// Automated Control Systems
void automaticSensorBasedControl() {
    if (systemStatus.system_mode != AUTOMATIC) return;

    if (!coreProcessSensorsValid()) {
        debugLog(2, "Skipping automatic control - core flow/level data invalid");
        return;
    }

    // Quality probes enhance their matching action only when present. They do
    // not gate the base flow/level sequence.
    if (sensorChannelValid(0x08)) controlServoFromTurbidity();
    if (sensorChannelValid(0x04)) controlSolenoidsFromConductivity();
    
    // 3. Flow-based motor control
    controlMotorsFromFlow();
    
    // 4. Water quality triggered sequences
    if (sensorChannelValid(0x08) || sensorChannelValid(0x04)) {
        evaluateWaterQualityTriggers();
    }
    
    // 5. Update LED indicators based on current state
    updateAutomaticLEDIndicators();
}

bool areSensorsValid() {
    bool valid = true;

    if (sensorData.timestamp == 0 || (millis() - sensorData.timestamp) > SENSOR_TIMEOUT_MS) {
        debugLog(2, "Sensor payload is stale");
        valid = false;
    }
    
    if (isnan_custom(sensorData.turbidity) || sensorData.turbidity < 0 || sensorData.turbidity > 1000) {
        debugLog(2, "Invalid turbidity reading: " + String(sensorData.turbidity));
        valid = false;
    }
    
    if (isnan_custom(sensorData.conductivity) || sensorData.conductivity < 0 || sensorData.conductivity > 5000) {
        debugLog(2, "Invalid conductivity reading: " + String(sensorData.conductivity));
        valid = false;
    }
    
    if (isnan_custom(sensorData.flow_rate) || sensorData.flow_rate < 0 || sensorData.flow_rate > 30) {
        debugLog(2, "Invalid flow rate reading: " + String(sensorData.flow_rate));
        valid = false;
    }

    if (isnan_custom(sensorData.temperature) || sensorData.temperature < -10 || sensorData.temperature > 100) {
        debugLog(2, "Invalid temperature reading: " + String(sensorData.temperature));
        valid = false;
    }

    if (isnan_custom(sensorData.tds) || sensorData.tds < 0 || sensorData.tds > 5000) {
        debugLog(2, "Invalid TDS reading: " + String(sensorData.tds));
        valid = false;
    }

    if (sensorData.water_level < 0 || sensorData.water_level > 100) {
        debugLog(2, "Invalid water level reading: " + String(sensorData.water_level));
        valid = false;
    }
    
    return valid;
}

bool sensorChannelValid(uint8_t bit) {
    return (waterQualityDiagnostics.validityMask & bit) != 0;
}

bool coreProcessSensorsValid() {
    if (sensorData.timestamp == 0 ||
        (millis() - sensorData.timestamp) > SENSOR_TIMEOUT_MS) return false;
    // Flow owns the base transfer sequence. Level and quality probes add their
    // matching safety/control decisions only after they prove present.
    return sensorChannelValid(0x01);
}

void controlServoFromTurbidity() {
    if (systemStatus.servo_manual_override) return;
    
    static float lastTurbidity = 0;
    static unsigned long lastTurbidityChange = 0;
    const float TURBIDITY_CHANGE_THRESHOLD = 5.0; // NTU change threshold
    const unsigned long MIN_CHANGE_TIME = 5000; // 5 seconds between changes
    
    unsigned long currentTime = millis();
    
    // Calculate turbidity trend
    float turbidityChange = sensorData.turbidity - lastTurbidity;
    float turbidityTrend = turbState.changeRate; // Use the calculated change rate
    
    // Only adjust servo if significant change and enough time passed
    if (abs(turbidityChange) > TURBIDITY_CHANGE_THRESHOLD && 
        (currentTime - lastTurbidityChange) > MIN_CHANGE_TIME) {
        
        if (sensorData.turbidity > TURBIDITY_TRIGGER) {
            // High turbidity - open servo to allow flow for cleaning
            if (!systemStatus.servo_state) {
                setServoAngle(SERVO_OPEN_ANGLE);
                logSystemEvent("Servo opened - High turbidity: " + String(sensorData.turbidity, 1) + " NTU", 0, "AUTO");
            }
        } else if (sensorData.turbidity < (TURBIDITY_TRIGGER - 15)) {
            // Good turbidity - close servo to conserve water
            if (systemStatus.servo_state) {
                setServoAngle(SERVO_CLOSED_ANGLE);
                logSystemEvent("Servo closed - Normal turbidity: " + String(sensorData.turbidity, 1) + " NTU", 0, "AUTO");
            }
        }
        
        lastTurbidity = sensorData.turbidity;
        lastTurbidityChange = currentTime;
    }
    
    // Progressive servo control based on turbidity level
    if (sensorData.turbidity > TURBIDITY_TRIGGER && !systemStatus.servo_manual_override) {
        // Map turbidity to servo angle (more turbidity = more open)
        int targetAngle = map(constrain(sensorData.turbidity, TURBIDITY_TRIGGER, 100), 
                             TURBIDITY_TRIGGER, 100, 45, 90);
        
        if (abs(currentServoAngle - targetAngle) > 5) { // Only move if significant difference
            setServoAngle(targetAngle);
            debugLog(2, "Progressive servo control - Turbidity: " + String(sensorData.turbidity) + 
                     " -> Angle: " + String(targetAngle));
        }
    }
}

void controlSolenoidsFromConductivity() {
    const float COND_LOW_THRESHOLD = 150.0;  // µS/cm - too pure, need minerals
    const float COND_HIGH_THRESHOLD = 600.0; // µS/cm - too conductive, need dilution
    const float COND_HYSTERESIS = 25.0;      // Hysteresis to prevent rapid cycling
    
    static bool wasLowConductivity = false;
    static bool wasHighConductivity = false;
    
    // Solenoid 1 control - Add minerals when conductivity too low
    if (!systemStatus.solenoid1_manual_override) {
        if (sensorData.conductivity < COND_LOW_THRESHOLD) {
            if (!systemStatus.solenoid1_status) {
                digitalWrite(SOLENOID1_PIN, HIGH);
                systemStatus.solenoid1_status = true;
                logSystemEvent("Solenoid1 opened - Low conductivity: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
            }
            wasLowConductivity = true;
        } else if (sensorData.conductivity > (COND_LOW_THRESHOLD + COND_HYSTERESIS) && wasLowConductivity) {
            if (systemStatus.solenoid1_status) {
                digitalWrite(SOLENOID1_PIN, LOW);
                systemStatus.solenoid1_status = false;
                logSystemEvent("Solenoid1 closed - Conductivity normalized: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
            }
            wasLowConductivity = false;
        }
    }
    
    // Solenoid 2 control - Add fresh water when conductivity too high
    if (!systemStatus.solenoid2_manual_override) {
        if (sensorData.conductivity > COND_HIGH_THRESHOLD) {
            if (!systemStatus.solenoid2_status) {
                digitalWrite(SOLENOID2_PIN, HIGH);
                systemStatus.solenoid2_status = true;
                logSystemEvent("Solenoid2 opened - High conductivity: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
            }
            wasHighConductivity = true;
        } else if (sensorData.conductivity < (COND_HIGH_THRESHOLD - COND_HYSTERESIS) && wasHighConductivity) {
            if (systemStatus.solenoid2_status) {
                digitalWrite(SOLENOID2_PIN, LOW);
                systemStatus.solenoid2_status = false;
                logSystemEvent("Solenoid2 closed - Conductivity normalized: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
            }
            wasHighConductivity = false;
        }
    }
}

void controlMotorsFromFlow() {
    const float FLOW_LOW_THRESHOLD = 0.5;    // L/min - minimum flow to run motors
    const float FLOW_HIGH_THRESHOLD = 8.0;   // L/min - maximum safe flow
    const unsigned long MOTOR_MIN_RUNTIME = 30000; // 30 seconds minimum runtime
    
    static unsigned long motor1LastStart = 0;
    static unsigned long motor2LastStart = 0;
    
    unsigned long currentTime = millis();
    
    // Motor 1 - Flow-dependent operation
    if (!systemStatus.motor1_manual_override) {
        bool shouldRunMotor1 = (sensorData.flow_rate >= FLOW_LOW_THRESHOLD && 
                               sensorData.flow_rate <= FLOW_HIGH_THRESHOLD &&
                               sensorData.turbidity < TURBIDITY_MAX &&
                               sensorData.water_level <= TANK_HIGH_THRESHOLD_PERCENT);
        
        if (shouldRunMotor1 && !systemStatus.motor1_running) {
            digitalWrite(MOTOR1_PIN, HIGH);
            systemStatus.motor1_running = true;
            motor1LastStart = currentTime;
            logSystemEvent("Motor1 started - Flow: " + String(sensorData.flow_rate, 2) + " L/min", 0, "AUTO");
        } else if (!shouldRunMotor1 && systemStatus.motor1_running && 
                  (currentTime - motor1LastStart) > MOTOR_MIN_RUNTIME) {
            digitalWrite(MOTOR1_PIN, LOW);
            systemStatus.motor1_running = false;
            logSystemEvent("Motor1 stopped - Flow: " + String(sensorData.flow_rate, 2) + " L/min", 0, "AUTO");
        }
    }
    
    // Motor 2 - Water quality dependent operation
    if (!systemStatus.motor2_manual_override) {
        bool shouldRunMotor2 = (sensorData.conductivity >= CONDUCTIVITY_MIN && 
                               sensorData.conductivity <= CONDUCTIVITY_MAX &&
                               sensorData.tds >= TDS_MIN && 
                               sensorData.tds <= TDS_MAX &&
                               sensorData.water_level <= TANK_HIGH_THRESHOLD_PERCENT);
        
        if (shouldRunMotor2 && !systemStatus.motor2_running) {
            digitalWrite(MOTOR2_PIN, HIGH);
            systemStatus.motor2_running = true;
            motor2LastStart = currentTime;
            logSystemEvent("Motor2 started - Conductivity: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
        } else if (!shouldRunMotor2 && systemStatus.motor2_running && 
                  (currentTime - motor2LastStart) > MOTOR_MIN_RUNTIME) {
            digitalWrite(MOTOR2_PIN, LOW);
            systemStatus.motor2_running = false;
            logSystemEvent("Motor2 stopped - Conductivity: " + String(sensorData.conductivity, 1) + " µS/cm", 0, "AUTO");
        }
    }
    
    // Motor 3 - Emergency and high-flow situations
    if (!systemStatus.motor3_manual_override) {
        bool shouldRunMotor3 = (sensorData.flow_rate > 15.0 || // High flow emergency
                               sensorData.turbidity > (TURBIDITY_TRIGGER * 2) || // Very poor quality
                               cleaningInProgress);
        
        if (shouldRunMotor3 && !systemStatus.motor3_running) {
            digitalWrite(MOTOR3_PIN, HIGH);
            systemStatus.motor3_running = true;
            logSystemEvent("Motor3 activated - Emergency/High flow: " + String(sensorData.flow_rate, 2) + " L/min", 0, "AUTO");
        } else if (!shouldRunMotor3 && systemStatus.motor3_running) {
            digitalWrite(MOTOR3_PIN, LOW);
            systemStatus.motor3_running = false;
            logSystemEvent("Motor3 deactivated", 0, "AUTO");
        }
    }
}

void evaluateWaterQualityTriggers() {
    static unsigned long lastQualityCheck = 0;
    const int POOR_READING_THRESHOLD = 3; // Number of consecutive poor readings to trigger action
    const unsigned long QUALITY_CHECK_INTERVAL = 10000; // 10 seconds
    
    unsigned long currentTime = millis();
    
    if (currentTime - lastQualityCheck < QUALITY_CHECK_INTERVAL) return;
    
    // Check for consistently poor water quality
    bool currentPoorQuality =
        (sensorChannelValid(0x08) && sensorData.turbidity > TURBIDITY_TRIGGER) ||
        (sensorChannelValid(0x04) &&
         (sensorData.conductivity < CONDUCTIVITY_MIN ||
          sensorData.conductivity > CONDUCTIVITY_MAX));
    
    if (currentPoorQuality) {
        g_consecutivePoorReadings++;
        
        if (g_consecutivePoorReadings >= POOR_READING_THRESHOLD && 
            !systemStatus.sequence_active && 
            !cleaningInProgress) {
            
            // Trigger automatic cleaning sequence
            debugLog(1, "Poor water quality detected - triggering automatic sequence");
            logSystemEvent("Auto sequence triggered - Turbidity: " + String(sensorData.turbidity) + 
                          ", Conductivity: " + String(sensorData.conductivity), 1, "AUTO");
            
            startSequence();
            g_consecutivePoorReadings = 0; // Reset counter
        }
    } else {
        g_consecutivePoorReadings = 0; // Reset if quality is good
    }
    
    lastQualityCheck = currentTime;
}

void updateAutomaticLEDIndicators() {
    // LED3 shows system mode and status
    if (systemStatus.emergency_state) {
        setRGBLED3(255, 0, 0); // Red - Emergency
    } else if (systemStatus.sequence_active) {
        setRGBLED3(255, 165, 0); // Orange - Sequence active
    } else if (cleaningInProgress) {
        setRGBLED3(0, 255, 255); // Cyan - Cleaning
    } else {
        // Normal operation - color based on overall water quality
        float qualityScore = calculateWaterQualityScore();
        if (qualityScore > 0.7) {
            setRGBLED3(0, 255, 0); // Green - Good quality
        } else if (qualityScore > 0.4) {
            setRGBLED3(255, 255, 0); // Yellow - Fair quality
        } else {
            setRGBLED3(255, 0, 0); // Red - Poor quality
        }
    }
    
    // LED4 shows specific sensor status
    if (sensorData.turbidity > TURBIDITY_TRIGGER) {
        setRGBLED4(255, 0, 0); // Red - High turbidity
    } else if (sensorData.conductivity < CONDUCTIVITY_MIN || sensorData.conductivity > CONDUCTIVITY_MAX) {
        setRGBLED4(255, 255, 0); // Yellow - Conductivity out of range
    } else {
        setRGBLED4(0, 255, 0); // Green - All parameters normal
    }
}

float calculateWaterQualityScore() {
    float score = 1.0;
    
    // Turbidity component (40% weight)
    float turbidityScore = 1.0 - (sensorData.turbidity / TURBIDITY_MAX);
    score *= (0.4 + 0.6 * constrain(turbidityScore, 0.0, 1.0));
    
    // Conductivity component (30% weight)
    float condScore = 1.0 - abs(sensorData.conductivity - 350.0) / 350.0; // Center around 350 µS/cm
    score *= (0.3 + 0.7 * constrain(condScore, 0.0, 1.0));
    
    // TDS component (30% weight)
    float tdsScore = 1.0 - (sensorData.tds / TDS_MAX);
    score *= (0.3 + 0.7 * constrain(tdsScore, 0.0, 1.0));
    
    return constrain(score, 0.0, 1.0);
}

void updateSensorTrends() {
    static unsigned long lastTrendUpdate = 0;
    const unsigned long TREND_UPDATE_INTERVAL = 5000; // 5 seconds
    
    if (millis() - lastTrendUpdate < TREND_UPDATE_INTERVAL) return;
    
    // Calculate moving averages and trends
    turbState.changeRate = calculateTrend(turbState.value, millis() - turbState.lastReadTime);
    condState.changeRate = calculateTrend(condState.value, millis() - condState.lastReadTime);
    flowState.changeRate = calculateTrend(flowState.value, millis() - flowState.lastReadTime);
    
    lastTrendUpdate = millis();
}

float calculateTrend(float currentValue, unsigned long timeDelta) {
    static float lastValue = 0;
    static bool firstCall = true;
    
    if (firstCall) {
        lastValue = currentValue;
        firstCall = false;
        return 0.0;
    }
    
    if (timeDelta == 0) return 0.0;
    
    float trend = (currentValue - lastValue) / (timeDelta / 1000.0); // Change per second
    lastValue = currentValue;
    
    return trend;
}

// Sequence Management
bool sensorInputsEnabled() {
    return sensorProfile == SENSOR_PROFILE_CONNECTED;
}

bool manualControlOwnsOutputs() {
    return systemStatus.system_mode == MANUAL ||
           systemStatus.motor1_manual_override || systemStatus.motor2_manual_override ||
           systemStatus.motor3_manual_override || systemStatus.solenoid1_manual_override ||
           systemStatus.solenoid2_manual_override || systemStatus.servo_manual_override;
}

void determineSystemPriority() {
    if (systemStatus.emergency_state) {
        systemStatus.current_priority = PRIORITY_EMERGENCY;
        return;
    }

    if (manualControlOwnsOutputs()) {
        systemStatus.current_priority = PRIORITY_MANUAL_OVERRIDE;
        return;
    }

    if (systemStatus.sequence_active || cleaningInProgress || commissioningActive) {
        systemStatus.current_priority = PRIORITY_ACTIVE_SEQUENCE;
        return;
    }

    bool turbidityTrigger = sensorChannelValid(0x08) &&
                            sensorData.turbidity > TURBIDITY_TRIGGER;
    bool lowLevelTrigger = sensorChannelValid(0x20) &&
                           sensorData.water_level < TANK_LOW_THRESHOLD_PERCENT;
    if (sensorInputsEnabled() && coreProcessSensorsValid() &&
        (turbidityTrigger || lowLevelTrigger)) {
        systemStatus.current_priority = PRIORITY_SENSOR_TRIGGERS;
        return;
    }

    if (sensorInputsEnabled() && coreProcessSensorsValid() && progressiveCycle.autoAdvance) {
        systemStatus.current_priority = PRIORITY_PROGRESSIVE_CYCLE;
        return;
    }
    
    systemStatus.current_priority = PRIORITY_ROUTINE_CONTROLS;
}

void enterAlpineStandby() {
    if (alpineStandbyOutputsSafe) return;
    digitalWrite(MOTOR1_PIN, LOW);
    digitalWrite(MOTOR2_PIN, LOW);
    digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW);
    digitalWrite(SOLENOID2_PIN, LOW);
    setServoAngle(SERVO_CLOSED_ANGLE);
    systemStatus.motor1_running = false;
    systemStatus.motor2_running = false;
    systemStatus.motor3_running = false;
    systemStatus.solenoid1_status = false;
    systemStatus.solenoid2_status = false;
    systemStatus.sequence_state = SEQ_IDLE;
    processState.action = "STANDBY_MONITORING";
    alpineStandbyOutputsSafe = true;
    logSystemEvent("Alpine standby: sensors active, valves and motors closed", 0, "AUTO");
}

void stopIdleRelayProof() {
    setServoAngle(SERVO_CLOSED_ANGLE);
    idleRelayProofActive = false;
    idleRelayProofStep = 0;
    lastIdleRelayProofAt = millis();
    alpineStandbyOutputsSafe = true;
}

void startIdleRelayProof() {
    if (idleRelayProofActive || systemStatus.emergency_state ||
        manualControlOwnsOutputs()) return;
    idleRelayProofActive = true;
    idleRelayProofStep = 0;
    idleRelayProofStepStartedAt = millis();
    alpineStandbyOutputsSafe = false;
    setServoAngle(SERVO_OPEN_ANGLE);
    processState.action = "MONITORING_SERVO_OPEN";
    logSystemEvent("Continuous monitoring: intake servo opened for flow sample", 0, "AUTO");
}

void updateIdleRelayProof() {
    if (!idleRelayProofActive) return;
    if (systemStatus.emergency_state || manualControlOwnsOutputs()) {
        stopIdleRelayProof();
        return;
    }

    // Flow is the hand-off from intake monitoring to treatment. Close the
    // sampling servo immediately, evaluate every quality channel that is
    // actually present, then begin at Motor 1 (the reviewed 1 -> 2 -> 3 path).
    if (sensorChannelValid(0x01) && sensorData.flow_rate >= FLOW_START_THRESHOLD) {
        bool turbidityTrigger = sensorChannelValid(0x08) &&
                                (sensorData.turbidity >= TURBIDITY_TOW_TRIGGER ||
                                 processState.turbidity_predicted >= TURBIDITY_TOW_TRIGGER);
        bool conductivityTrigger = sensorChannelValid(0x04) &&
                                   (sensorData.conductivity < CONDUCTIVITY_MIN ||
                                    sensorData.conductivity > CONDUCTIVITY_MAX);
        bool temperatureTrigger = sensorChannelValid(0x02) &&
                                  (sensorData.temperature < TEMP_MIN ||
                                   sensorData.temperature > TEMP_MAX);
        bool levelTrigger = sensorChannelValid(0x20) &&
                            sensorData.water_level < TANK_LOW_THRESHOLD_PERCENT;
        stopIdleRelayProof();
        startMotorSequenceAfterMonitoring(turbidityTrigger || conductivityTrigger ||
                                          temperatureTrigger || levelTrigger);
        return;
    }

    if (millis() - idleRelayProofStepStartedAt >= IDLE_RELAY_PROOF_ON_MS) {
        stopIdleRelayProof();
        processState.action = "MONITORING_SERVO_CLOSED";
        logSystemEvent("Continuous monitoring: no flow, intake servo closed", 0, "AUTO");
    }
}

void updateContinuousServoMonitoring() {
    bool blocked = !alpineContinuousMonitoring ||
                   systemStatus.system_mode != AUTOMATIC ||
                   systemStatus.emergency_state || commissioningActive ||
                   bootSelfStartPending || systemStatus.sequence_active ||
                   cleaningInProgress || manualControlOwnsOutputs();
    if (blocked) {
        if (continuousMonitorServoOpen) {
            setServoAngle(SERVO_CLOSED_ANGLE);
            continuousMonitorServoOpen = false;
        }
        continuousMonitorServoChangedAt = 0;
        return;
    }

    // A valid flow pulse immediately owns the hand-off. Close the intake,
    // evaluate only connected quality channels, and start the reviewed motor
    // sequence at Motor 1.
    if (sensorChannelValid(0x01) && sensorData.flow_rate >= FLOW_START_THRESHOLD) {
        bool turbidityTrigger = sensorChannelValid(0x08) &&
                                (sensorData.turbidity >= TURBIDITY_TOW_TRIGGER ||
                                 processState.turbidity_predicted >= TURBIDITY_TOW_TRIGGER);
        bool conductivityTrigger = sensorChannelValid(0x04) &&
                                   (sensorData.conductivity < CONDUCTIVITY_MIN ||
                                    sensorData.conductivity > CONDUCTIVITY_MAX);
        bool temperatureTrigger = sensorChannelValid(0x02) &&
                                  (sensorData.temperature < TEMP_MIN ||
                                   sensorData.temperature > TEMP_MAX);
        bool levelTrigger = sensorChannelValid(0x20) &&
                            sensorData.water_level < TANK_LOW_THRESHOLD_PERCENT;
        setServoAngle(SERVO_CLOSED_ANGLE);
        continuousMonitorServoOpen = false;
        continuousMonitorServoChangedAt = 0;
        startMotorSequenceAfterMonitoring(turbidityTrigger || conductivityTrigger ||
                                          temperatureTrigger || levelTrigger);
        return;
    }

    unsigned long now = millis();
    unsigned long interval = continuousMonitorServoOpen ?
                             IDLE_RELAY_PROOF_ON_MS : IDLE_RELAY_PROOF_GAP_MS;
    if (continuousMonitorServoChangedAt != 0 &&
        now - continuousMonitorServoChangedAt < interval) return;

    continuousMonitorServoOpen = !continuousMonitorServoOpen;
    continuousMonitorServoChangedAt = now;
    setServoAngle(continuousMonitorServoOpen ? SERVO_OPEN_ANGLE : SERVO_CLOSED_ANGLE);
    processState.action = continuousMonitorServoOpen ?
                          "MONITORING_SERVO_OPEN" : "MONITORING_SERVO_CLOSED";
    logSystemEvent(continuousMonitorServoOpen ?
                   "Continuous monitoring: servo open" :
                   "Continuous monitoring: servo closed", 0, "AUTO");
}

void updateAlpineFlowController() {
    if (idleRelayProofActive) {
        updateIdleRelayProof();
        return;
    }
    if (!alpineContinuousMonitoring || systemStatus.system_mode != AUTOMATIC ||
        systemStatus.emergency_state || commissioningActive || bootSelfStartPending ||
        manualControlOwnsOutputs()) return;

    if (!sensorInputsEnabled() || !coreProcessSensorsValid()) {
        if (!systemStatus.sequence_active) {
            enterAlpineStandby();
            if (lastIdleRelayProofAt == 0 ||
                millis() - lastIdleRelayProofAt >= IDLE_RELAY_PROOF_INTERVAL_MS) {
                startIdleRelayProof();
            }
        }
        return;
    }

    if (systemStatus.sequence_active) return;

    enterAlpineStandby();
    if (lastIdleRelayProofAt == 0 ||
        millis() - lastIdleRelayProofAt >= IDLE_RELAY_PROOF_INTERVAL_MS) {
        startIdleRelayProof();
    }
}

void finishAlpineSequence(const String& reason) {
    digitalWrite(MOTOR1_PIN, LOW);
    digitalWrite(MOTOR2_PIN, LOW);
    digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW);
    digitalWrite(SOLENOID2_PIN, LOW);
    setServoAngle(SERVO_CLOSED_ANGLE);
    systemStatus.motor1_running = false;
    systemStatus.motor2_running = false;
    systemStatus.motor3_running = false;
    systemStatus.solenoid1_status = false;
    systemStatus.solenoid2_status = false;
    systemStatus.sequence_active = false;
    systemStatus.sequence_paused = false;
    systemStatus.sequence_state = SEQ_IDLE;
    alpineContinuousMonitoring = true;
    alpineStandbyOutputsSafe = false;
    enterAlpineStandby();
    logSystemEvent(reason, 0, "SEQ");
}

void startSequence() {
    if (systemStatus.sequence_active) return;
    beginDppCycleTracking();
    
    systemStatus.sequence_active = true;
    systemStatus.sequence_paused = false;
    sequenceStartTime = millis();
    systemStatus.sequence_state = SEQ_SERVO_ACTIVE;
    
    setRGBLED3(255, 255, 0);
    setRGBLED4(255, 255, 0);
    
    setServoAngle(SERVO_OPEN_ANGLE);
    processState.action = "SEQUENCE_SERVO_ACTIVE";
    
    logSystemEvent("Sequence STARTED: Turbidity=" + String(sensorData.turbidity, 1), 0, "SEQ");
}

void startMotorSequenceAfterMonitoring(bool qualityTrigger) {
    if (systemStatus.sequence_active) return;
    beginDppCycleTracking();

    systemStatus.sequence_active = true;
    systemStatus.sequence_paused = false;
    // updateSequence uses cumulative phase boundaries. Offset the clock by the
    // servo phase because continuous monitoring already performed that intake
    // action and closed the servo when flow was detected.
    sequenceStartTime = millis() - SERVO_ACTION_DURATION;
    systemStatus.sequence_state = SEQ_MOTOR1_ACTIVE;
    setServoAngle(SERVO_CLOSED_ANGLE);
    digitalWrite(MOTOR1_PIN, HIGH);
    digitalWrite(SOLENOID1_PIN, HIGH);
    systemStatus.motor1_running = true;
    systemStatus.solenoid1_status = true;
    alpineStandbyOutputsSafe = false;
    processState.action = qualityTrigger ? "INCOMING_FLOW_QUALITY_TRIGGER_MOTOR1" :
                                           "INCOMING_FLOW_BASE_MOTOR1";
    logSystemEvent("Flow detected: servo closed, quality evaluated, Motor1 started", 0, "SEQ");
}

void updateSequence() {
    if (!systemStatus.sequence_active || systemStatus.sequence_paused) return;
    
    unsigned long currentTime = millis();
    unsigned long elapsed = currentTime - sequenceStartTime;
    
    switch(systemStatus.sequence_state) {
        case SEQ_SERVO_ACTIVE:
            if (elapsed >= SERVO_ACTION_DURATION) {
                systemStatus.servo_state = false;
                setServoAngle(SERVO_CLOSED_ANGLE);
                systemStatus.sequence_state = SEQ_MOTOR1_ACTIVE;
                digitalWrite(MOTOR1_PIN, HIGH);
                digitalWrite(SOLENOID1_PIN, HIGH);
                systemStatus.motor1_running = true;
                systemStatus.solenoid1_status = true;
                setRGBLED3(0, 255, 0);
                logSystemEvent("Sequence: Servo closed, Motor1 started", 0, "SEQ");
            }
            break;
                
        case SEQ_MOTOR1_ACTIVE:
            if (elapsed >= SERVO_ACTION_DURATION + MOTOR1_RUN_DURATION) {
                digitalWrite(MOTOR1_PIN, LOW);
                digitalWrite(SOLENOID1_PIN, LOW);
                systemStatus.motor1_running = false;
                systemStatus.solenoid1_status = false;
                systemStatus.sequence_state = SEQ_MOTOR2_ACTIVE;
                digitalWrite(MOTOR2_PIN, HIGH);
                digitalWrite(SOLENOID2_PIN, HIGH);
                systemStatus.motor2_running = true;
                systemStatus.solenoid2_status = true;
                setRGBLED4(0, 255, 0);
                logSystemEvent("Sequence: Motor1 stopped, Motor2 started", 0, "SEQ");
            }
            break;
                
        case SEQ_MOTOR2_ACTIVE:
            if (elapsed >= SERVO_ACTION_DURATION + MOTOR1_RUN_DURATION + MOTOR2_RUN_DURATION) {
                digitalWrite(MOTOR2_PIN, LOW);
                digitalWrite(SOLENOID2_PIN, LOW);
                systemStatus.motor2_running = false;
                systemStatus.solenoid2_status = false;
                systemStatus.sequence_state = SEQ_MOTOR3_ACTIVE;
                digitalWrite(MOTOR3_PIN, HIGH);
                systemStatus.motor3_running = true;
                setRGBLED3(0, 0, 255);
                setRGBLED4(0, 0, 255);
                logSystemEvent("Sequence: Motor2 stopped, Motor3 started", 0, "SEQ");
            }
            break;
                
        case SEQ_MOTOR3_ACTIVE:
            if (elapsed >= SERVO_ACTION_DURATION + MOTOR1_RUN_DURATION +
                           MOTOR2_RUN_DURATION + MOTOR3_RUN_DURATION) {
                digitalWrite(MOTOR3_PIN, LOW);
                systemStatus.motor3_running = false;
                publishDppWashEvent("automatic");
                resetSequence();
                logSystemEvent("Sequence: Motor3 stopped, sequence completed", 0, "SEQ");
            }
            break;
    }

    const unsigned long sequenceTimeout = SERVO_ACTION_DURATION + MOTOR1_RUN_DURATION +
                                          MOTOR2_RUN_DURATION + MOTOR3_RUN_DURATION + 30000UL;
    if (elapsed > sequenceTimeout) {
        logSystemEvent("Sequence TIMEOUT - forcing reset", 2, "SEQ");
        resetSequence();
    }
}

void pauseSequence() {
    if (systemStatus.sequence_active && !systemStatus.sequence_paused) {
        systemStatus.sequence_paused = true;
        systemStatus.sequence_pause_time = millis();
        
        setServoAngle(SERVO_CLOSED_ANGLE);
        digitalWrite(MOTOR1_PIN, LOW);
        digitalWrite(MOTOR2_PIN, LOW);
        digitalWrite(MOTOR3_PIN, LOW);
        digitalWrite(SOLENOID1_PIN, LOW);
        digitalWrite(SOLENOID2_PIN, LOW);
        
        systemStatus.motor1_running = false;
        systemStatus.motor2_running = false;
        systemStatus.motor3_running = false;
        systemStatus.solenoid1_status = false;
        systemStatus.solenoid2_status = false;
        
        setRGBLED3(255, 0, 0);
        setRGBLED4(255, 0, 0);
        
        logSystemEvent("Sequence PAUSED", 0, "SEQ");
    }
}

void resumeSequence() {
    if (systemStatus.sequence_paused) {
        systemStatus.sequence_paused = false;
        sequenceStartTime += (millis() - systemStatus.sequence_pause_time);
        
        switch (systemStatus.sequence_state) {
            case SEQ_SERVO_ACTIVE:
                setServoAngle(SERVO_OPEN_ANGLE);
                setRGBLED3(255, 255, 0);
                break;
            case SEQ_MOTOR1_ACTIVE:
                digitalWrite(MOTOR1_PIN, HIGH);
                digitalWrite(SOLENOID1_PIN, HIGH);
                systemStatus.motor1_running = true;
                systemStatus.solenoid1_status = true;
                setRGBLED3(0, 255, 0);
                break;
            case SEQ_MOTOR2_ACTIVE:
                digitalWrite(MOTOR2_PIN, HIGH);
                digitalWrite(SOLENOID2_PIN, HIGH);
                systemStatus.motor2_running = true;
                systemStatus.solenoid2_status = true;
                setRGBLED4(0, 255, 0);
                break;
            case SEQ_MOTOR3_ACTIVE:
                digitalWrite(MOTOR3_PIN, HIGH);
                systemStatus.motor3_running = true;
                setRGBLED3(0, 0, 255);
                setRGBLED4(0, 0, 255);
                break;
        }
        
        logSystemEvent("Sequence RESUMED", 0, "SEQ");
    }
}

// FIXED: resetSequence() now clears counters, runs calibration, and clears emergency.
void resetSequence() {
    systemStatus.sequence_active = false;
    systemStatus.sequence_paused = false;
    systemStatus.sequence_state = SEQ_IDLE;
    
    setServoAngle(SERVO_CLOSED_ANGLE);
    digitalWrite(MOTOR1_PIN, LOW);
    digitalWrite(MOTOR2_PIN, LOW);
    digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW);
    digitalWrite(SOLENOID2_PIN, LOW);
    
    systemStatus.motor1_running = false;
    systemStatus.motor2_running = false;
    systemStatus.motor3_running = false;
    systemStatus.solenoid1_status = false;
    systemStatus.solenoid2_status = false;
    
    setRGBLED3(0, 0, 0);
    setRGBLED4(0, 0, 0);
    
    // ---- NEW: reset trigger counters ----
    g_consecutivePoorReadings = 0;
    g_consecutivePoorPredictions = 0;
    
    // ---- NEW: run calibration to get fresh baselines ----
    calibrateSensors();
    
    // ---- NEW: clear manual overrides so auto mode can take over again ----
    systemStatus.motor1_manual_override = false;
    systemStatus.motor2_manual_override = false;
    systemStatus.motor3_manual_override = false;
    systemStatus.solenoid1_manual_override = false;
    systemStatus.solenoid2_manual_override = false;
    systemStatus.servo_manual_override = false;
    
    // Force re-evaluation of priority
    determineSystemPriority();
    
    logSystemEvent("Sequence RESET with calibration & counters cleared", 0, "SEQ");
}

// Cleaning System
void startCleaningSequence() {
    if (cleaningInProgress) return;
    
    cleaningInProgress = true;
    cleaningStartTime = millis();
    systemStatus.cleaning_sequence_count++;
    
    // Activate cleaning components
    digitalWrite(MOTOR1_PIN, HIGH);
    digitalWrite(MOTOR2_PIN, HIGH);
    systemStatus.motor1_running = true;
    systemStatus.motor2_running = true;
    
    setRGBLED3(0, 255, 255); // Cyan for cleaning
    setRGBLED4(0, 255, 255);
    
    debugLog(1, "Cleaning sequence started - Motors 1 & 2 activated");
    logSystemEvent("Cleaning sequence #" + String(systemStatus.cleaning_sequence_count) + " started", 0, "CLEAN");
}

void stopCleaningSequence() {
    if (!cleaningInProgress) return;
    
    // Deactivate cleaning components
    digitalWrite(MOTOR1_PIN, LOW);
    digitalWrite(MOTOR2_PIN, LOW);
    systemStatus.motor1_running = false;
    systemStatus.motor2_running = false;
    
    cleaningInProgress = false;
    
    setRGBLED3(0, 0, 0);
    setRGBLED4(0, 0, 0);
    
    debugLog(1, "Cleaning sequence stopped");
    logSystemEvent("Cleaning sequence stopped", 0, "CLEAN");
}

void restartCleaningSequence() {
    // Immediately start next cleaning sequence
    cleaningInProgress = true;
    cleaningStartTime = millis();
    systemStatus.cleaning_sequence_count++;
    startCleaningSequence();
    
    debugLog(1, "Cleaning sequence restarted - Count: " + String(systemStatus.cleaning_sequence_count));
}

void updateCleaningSequence() {
    // Add any ongoing cleaning sequence logic here
    unsigned long currentCleaningTime = millis() - cleaningStartTime;
    
    // Phase-based cleaning control
    if (currentCleaningTime < 10000) {
        // Phase 1: High intensity cleaning
        digitalWrite(MOTOR1_PIN, HIGH);
        digitalWrite(MOTOR2_PIN, HIGH);
        setRGBLED3(255, 255, 0); // Yellow for phase 1
    } else if (currentCleaningTime < 20000) {
        // Phase 2: Medium intensity cleaning
        digitalWrite(MOTOR1_PIN, HIGH);
        digitalWrite(MOTOR2_PIN, LOW);
        setRGBLED3(0, 255, 0); // Green for phase 2
    } else {
        // Phase 3: Final rinse
        digitalWrite(MOTOR1_PIN, LOW);
        digitalWrite(MOTOR2_PIN, HIGH);
        setRGBLED3(0, 0, 255); // Blue for phase 3
    }
}

// FIXED: Emergency with hysteresis and exit after safe period
void handleEmergency() {
    static unsigned long emergencyEnterTime = 0;
    if (!sensorInputsEnabled() && !manualEmergencyLatched) {
        return;
    }
    bool levelPresent = sensorChannelValid(0x20);
    bool flowPresent = sensorChannelValid(0x01);
    bool lowLevel = sensorInputsEnabled() && levelPresent && (sensorData.water_level <= 15);
    bool highLevel = sensorInputsEnabled() && levelPresent && (sensorData.water_level > 95);
    bool highFlow  = sensorInputsEnabled() && flowPresent && (sensorData.flow_rate > 25.0);
    
    if (manualEmergencyLatched || lowLevel || highLevel || highFlow) {
        if (!systemStatus.emergency_state) {
            systemStatus.emergency_state = true;
            systemStatus.system_state = EMERGENCY;
            emergencyEnterTime = millis();
            
            digitalWrite(MOTOR1_PIN, LOW);
            digitalWrite(MOTOR2_PIN, LOW);
            digitalWrite(MOTOR3_PIN, LOW);
            digitalWrite(SOLENOID1_PIN, LOW);
            digitalWrite(SOLENOID2_PIN, LOW);
            setServoAngle(SERVO_CLOSED_ANGLE);
            
            systemStatus.motor1_running = false;
            systemStatus.motor2_running = false;
            systemStatus.motor3_running = false;
            systemStatus.solenoid1_status = false;
            systemStatus.solenoid2_status = false;
            
            setRGBLED3(255, 0, 0);
            setRGBLED4(255, 0, 0);
            
            logSystemEvent(lowLevel ? "EMERGENCY SHUTDOWN: low tank level" : "EMERGENCY SHUTDOWN ACTIVATED", 3, "SAFETY");
        }
    } else {
        // Only leave emergency after 5 seconds of safe readings
        if (systemStatus.emergency_state && (millis() - emergencyEnterTime > 5000)) {
            systemStatus.emergency_state = false;
            systemStatus.system_state = NORMAL;
            setRGBLED3(0, 0, 0);
            setRGBLED4(0, 0, 0);
            logSystemEvent("EMERGENCY RECOVERY", 0, "SAFETY");
        }
    }
}

void monitorSystemHealth() {
    static unsigned long lastHealthCheck = 0;
    unsigned long currentTime = millis();
    
    if (currentTime - lastHealthCheck < 30000) return; // Check every 30 seconds
    
    // Check for sensor failures
    int failedSensors = 0;
    if (isnan_custom(sensorData.temperature)) failedSensors++;
    if (isnan_custom(sensorData.flow_rate)) failedSensors++;
    if (isnan_custom(sensorData.turbidity)) failedSensors++;
    
    if (failedSensors >= 2) {
        logSystemEvent("WARNING: Multiple sensor failures detected", 1, "HEALTH");
    }
    
    // Check memory usage
    if (eventIndex >= EVENT_HISTORY_SIZE - 5) {
        debugLog(2, "Event history nearly full");
    }
    
    // Check for system stability
    if (systemStatus.loop_time_ms > CRITICAL_LOOP_TIME_MS) {
        logSystemEvent("High loop time detected: " + String(systemStatus.loop_time_ms) + "ms", 1, "PERF");
    }
    
    lastHealthCheck = currentTime;
}

void updateSystemWatchdog() {
    static unsigned long lastWatchdogUpdate = 0;
    
    if (millis() - lastWatchdogUpdate >= 1000) {
        lastWatchdogUpdate = millis();
        
        if (systemStatus.loop_time_ms > CRITICAL_LOOP_TIME_MS) {
            debugLog(2, "Warning: High loop time detected");
        }
        
        if (millis() - lastSensorReadTime > SENSOR_TIMEOUT_MS) {
            debugLog(2, "Warning: Sensor data may be stale");
        }
    }
}

// Utility Functions
bool verifyPinInitialization() {
    bool allPinsOk = true;
    
    for (int i = 0; i < PIN_COUNT; i++) {
        if (digitalRead(kPins[i].pin) != LOW) {
            debugLog(3, "WARNING: Pin " + String(kPins[i].pin) + " not LOW");
            allPinsOk = false;
        }
    }
    
    return allPinsOk;
}

void performSystemSelfTest() {
    debugLog(1, "Starting system self-test...");
    
    if (verifyPinInitialization()) {
        debugLog(1, "Self-test PASSED - All pins initialized correctly");
    } else {
        debugLog(1, "Self-test WARNING - Some pins may not be initialized properly");
    }
    
    // Test sensor readings
    readAllSensors();
    if (areSensorsValid()) {
        debugLog(1, "Sensor self-test PASSED");
    } else {
        debugLog(1, "Sensor self-test WARNING - Some sensors may not be working properly");
    }
}

void resetSystem() {
    // Reset all states
    manualEmergencyLatched = false;
    systemStatus.emergency_state = false;
    systemStatus.system_state = NORMAL;
    systemStatus.sequence_active = false;
    systemStatus.sequence_paused = false;
    systemStatus.sequence_state = SEQ_IDLE;
    cleaningInProgress = false;
    
    // Reset manual overrides
    systemStatus.motor1_manual_override = false;
    systemStatus.motor2_manual_override = false;
    systemStatus.motor3_manual_override = false;
    systemStatus.solenoid1_manual_override = false;
    systemStatus.solenoid2_manual_override = false;
    systemStatus.servo_manual_override = false;
    
    // Turn off all outputs
    setServoAngle(SERVO_CLOSED_ANGLE);
    digitalWrite(MOTOR1_PIN, LOW);
    digitalWrite(MOTOR2_PIN, LOW);
    digitalWrite(MOTOR3_PIN, LOW);
    digitalWrite(SOLENOID1_PIN, LOW);
    digitalWrite(SOLENOID2_PIN, LOW);
    
    systemStatus.motor1_running = false;
    systemStatus.motor2_running = false;
    systemStatus.motor3_running = false;
    systemStatus.solenoid1_status = false;
    systemStatus.solenoid2_status = false;
    
    setRGBLED3(0, 0, 0);
    setRGBLED4(0, 0, 0);
    
    // Reset flow volumes
    flowVolumeMotor1 = 0.0;
    flowVolumeMotor2 = 0.0;
    accumulatedFlowVolume = 0.0;
    sensorData.flow_volume = 0.0;
    
    // Reset progressive cycle
    initializeProgressiveCycle();
    
    logSystemEvent("System RESET completed", 0, "SYSTEM");
}

void calibrateSensors() {
    logSystemEvent("Starting calibration verification", 0, "CALIB");

    int validSamples = 0;
    for (int i = 0; i < 10; i++) {
        readAllSensors();
        if (areSensorsValid()) validSamples++;
        delay(50);
    }

    bool verified = validSamples >= 8;
    flowState.isCalibrated = verified;
    tempState.isCalibrated = verified;
    condState.isCalibrated = verified;
    turbState.isCalibrated = verified;
    tdsState.isCalibrated = verified;
    levelState.isCalibrated = verified;

    // Restart adaptive learning after a deliberate calibration check. Static
    // scale/offset coefficients are never invented from live process water.
    for (int i = 0; i < 4; ++i) qualityBaselines[i] = AdaptiveBaseline();
    waterQualityDiagnostics = WaterQualityDiagnostics();

    logSystemEvent(verified ? "Calibration references verified" :
                              "Calibration verification failed",
                   verified ? 0 : 1, "CALIB");
}

void calculateAndPublishFlowVolume() {
    static unsigned long lastCalculationTime = 0;
    unsigned long currentTime = millis();
    
    // Handle millis() overflow
    if (currentTime < lastCalculationTime) {
        lastCalculationTime = currentTime;
        motor1StartTime = currentTime;
        motor2StartTime = currentTime;
        return;
    }
    
    float timeDelta = (currentTime - lastCalculationTime) / 60000.0; // Convert to minutes
    
    if (systemStatus.motor1_running && timeDelta > 0) {
        flowVolumeMotor1 += sensorData.flow_rate * timeDelta;
    }
    
    if (systemStatus.motor2_running && timeDelta > 0) {
        flowVolumeMotor2 += sensorData.flow_rate * timeDelta;
    }
    
    accumulatedFlowVolume = flowVolumeMotor1 + flowVolumeMotor2;
    sensorData.flow_volume = accumulatedFlowVolume;
    lastCalculationTime = currentTime;
}

// Memory utility function
#ifdef __arm__
// should use uinstd.h to define sbrk but Due causes a conflict
extern "C" char* sbrk(int incr);
#else  // __ARM__
extern char *__brkval;
#endif  // __arm__

int freeMemory() {
    char top;
#if defined(ARDUINO_ARCH_ZEPHYR)
    return 0;
#elif defined(__arm__)
    return &top - reinterpret_cast<char*>(sbrk(0));
#elif defined(CORE_TEENSY) || (ARDUINO > 103 && ARDUINO != 151)
    return &top - __brkval;
#else  // __arm__
    return __brkval ? &top - __brkval : &top - __malloc_heap_start;
#endif  // __arm__
}

void ensureBridgeTransport() {
    if (bridgeReady || millis() - lastBridgeInitAttempt < 5000) return;
    lastBridgeInitAttempt = millis();
    if (Bridge.begin()) {
        Bridge.provide("simpeller_command", handleBridgeCommand);
        bridgeReady = true;
    }
}

// Setup Function
void setup() {
    // RouterBridge owns the MCU/Linux transport and must be initialized before
    // Monitor/Serial. Reversing this order can leave the monitor advertised
    // while RPC notifications never reach the Linux application.
    for (int attempt = 0; attempt < 3 && !bridgeReady; ++attempt) {
        lastBridgeInitAttempt = millis();
        bridgeReady = Bridge.begin();
        if (!bridgeReady) delay(250);
    }

    DEBUG_SERIAL.begin(115200);
    // D0/RX and D1/TX are reserved for a newline-delimited UART RFID/NFC reader.
    Serial1.begin(9600);
    if (bridgeReady) {
        Bridge.provide("simpeller_command", handleBridgeCommand);
    }
    
    #ifdef ARDUINO_AVR_UNO
        delay(100);
    #else
        unsigned long startWait = millis();
        while (!DEBUG_SERIAL && (millis() - startWait) < 5000) {
            delay(10);
        }
    #endif
    
    debugLog(1, "Starting advanced water treatment system initialization...");
    
    // Initialize all system components
    initializeSystem();
    
    // Send initialization complete signal
    DEBUG_SERIAL.print("ARDUINO_READY:");
    DEBUG_SERIAL.print(MCU_SERIAL_NUMBER);
    DEBUG_SERIAL.print(",smartsink_unoq,FW:");
    DEBUG_SERIAL.println(FIRMWARE_VERSION);
    DEBUG_SERIAL.println("INIT_COMPLETE");
    
    logSystemEvent("Advanced system startup complete - All systems operational", 0, "SYSTEM");
    
    // Brief delay to ensure stability
    delay(500);

    // Power up into sensor standby. Incoming flow plus a water-quality trigger
    // starts filtration; standby never cycles pumps or valves by itself.
    systemStatus.system_mode = AUTOMATIC;
    systemStatus.current_priority = PRIORITY_ROUTINE_CONTROLS;
    sensorProfile = SENSOR_PROFILE_CONNECTED;
    alpineContinuousMonitoring = true;
    progressiveCycle.autoAdvance = false;
    alpineStandbyOutputsSafe = false;
    enterAlpineStandby();
}

void initializeSystem() {
    // Initialize all pins from kPins array
    for (int i = 0; i < PIN_COUNT; i++) {
        const PinEntry& pin = kPins[i];
        
        // Only set output mode for non-sensor pins
        if (strcmp(pin.type, "SENSOR") != 0) {
            pinMode(pin.pin, OUTPUT);
            digitalWrite(pin.pin, LOW);
        }
    }
    
    // Initialize RGB LED pins specifically
    const int rgbPins[] = {LED3_R_PIN, LED3_G_PIN, LED3_B_PIN, LED4_R_PIN, LED4_G_PIN, LED4_B_PIN};
    for (int i = 0; i < 6; i++) {
        pinMode(rgbPins[i], OUTPUT);
        digitalWrite(rgbPins[i], LOW);
    }
    
    // Initialize sensor pins
    pinMode(FLOW_SENSOR_PIN, INPUT_PULLUP);
    pinMode(TEMP_SENSOR_PIN, INPUT);
    pinMode(COND_SENSOR_PIN, INPUT);
    pinMode(TURB_SENSOR_PIN, INPUT);
    pinMode(LEVEL_SENSOR_PIN, INPUT);
    pinMode(FLOAT_SWITCH_PIN, INPUT_PULLUP);
    
    // Initialize servo
    setupServo();
    
    // Attach flow sensor interrupt
    attachInterrupt(digitalPinToInterrupt(FLOW_SENSOR_PIN), flowPulseCounter, FALLING);
    
    // Initialize systems
    initializeProgressiveCycle();
    
    // Perform tests
    performRGBTest();
    performSystemSelfTest();
    startCommissioningCheck();
    
    // Bridge was initialized and its command provider registered at the start
    // of setup(). Reinitializing it here removes that provider and makes Linux
    // calls to `simpeller_command` time out after every boot.

    logSystemEvent("System initialized with PinEntry structure", 0, "SYSTEM");
}

void applyLEDState() {
    // Keep a single non-blocking writer on the RGB pins. The previous static
    // LEDEngine write here immediately overwrote every heartbeat/flicker frame.
    updateDedicatedStatusLEDs();
}
// ==================== PREDICTIVE FUNCTIONS ====================

void updateTurbidityPrediction() {
    if (isnan_custom(sensorData.turbidity)) {
        logSystemEvent("Cannot update prediction - invalid turbidity reading", 1, "PREDICT");
        return;
    }
    
    unsigned long currentTime = millis();
    
    // Update the predictor
    turbidityPredictor.update(sensorData.turbidity, currentTime);
    
    // Get data processor analysis
    DataProcessor::PredictionResult analysis = 
        dataProcessor.analyzeTurbidity(sensorData.turbidity);
    
    // Enhanced logging with prediction data
    if (currentTime - turbidityPredictor.lastPredictionTime > 5000) {
        char predMsg[120];
        snprintf(predMsg, sizeof(predMsg),
                 "Turbidity: %.1f NTU, Predicted: %.1f NTU, Trend: %.2f NTU/s, Confidence: %.2f",
                 sensorData.turbidity,
                 turbidityPredictor.getNextPrediction(5000),
                 turbidityPredictor.trendSlope,
                 turbidityPredictor.confidence);
        debugLog(2, predMsg);
    }
    
    // Check for concerning trends
    if (turbidityPredictor.isRisingTrend(0.5) && 
        turbidityPredictor.confidence > 0.6) {
        float predictedIn10s = turbidityPredictor.getNextPrediction(10000);
        
        if (predictedIn10s > predictiveControl.turbidityCriticalThreshold) {
            char warningMsg[120];
            snprintf(warningMsg, sizeof(warningMsg),
                     "CRITICAL: Turbidity rising rapidly! Current: %.1f, Predicted in 10s: %.1f NTU",
                     sensorData.turbidity, predictedIn10s);
            logSystemEvent(warningMsg, 2, "PREDICT");
            
            // Preemptive action
            triggerPreemptiveCleaning();
        }
    }
}

float predictTurbidityWithFlow(float currentFlow, float currentTurbidity) {
    // Enhanced prediction considering flow rate influence
    static float lastFlowRate = 0.0;
    static unsigned long lastPredictionTime = 0;
    
    if (lastPredictionTime == 0) {
        lastPredictionTime = millis();
        lastFlowRate = currentFlow;
        return currentTurbidity;
    }
    
    unsigned long currentTime = millis();
    float timeDelta = (currentTime - lastPredictionTime) / 1000.0f; // seconds
    
    // Flow rate impact on turbidity
    // Higher flow can increase turbidity temporarily
    float flowImpact = 0.0;
    if (currentFlow > 2.0) { // Only significant above 2 L/min
        flowImpact = (currentFlow - 2.0) * 0.5; // 0.5 NTU per L/min above 2
    }
    
    // Base prediction from historical trend
    float basePrediction = turbidityPredictor.getNextPrediction(5000);
    
    // Adjust based on flow change
    float flowChange = currentFlow - lastFlowRate;
    float flowAdjustment = flowChange * predictiveControl.flowRateInfluence;
    
    float finalPrediction = basePrediction + flowImpact + flowAdjustment;
    
    lastFlowRate = currentFlow;
    lastPredictionTime = currentTime;
    
    return finalPrediction;
}

void triggerPreemptiveCleaning() {
    if (cleaningInProgress) return;
    
    debugLog(1, "Initiating preemptive cleaning based on turbidity prediction");
    logSystemEvent("Preemptive cleaning triggered by prediction", 1, "PREDICT");
    
    // Start cleaning sequence
    startCleaningSequence();
    
    // Adjust cleaning intensity based on prediction
    if (turbidityPredictor.predictedTurbidity > 70.0) {
        // Intensive cleaning
        digitalWrite(MOTOR1_PIN, HIGH);
        digitalWrite(MOTOR2_PIN, HIGH);
        digitalWrite(SOLENOID1_PIN, HIGH);
        setProcessLED("EMERGENCY_STOP");
        logSystemEvent("Intensive cleaning activated", 1, "CLEAN");
    } else {
        // Standard cleaning
        startCleaningSequence();
    }
}

// ==================== SERVO CONTROL WITH PREDICTION ====================

void controlServoPredictive() {
    if (systemStatus.servo_manual_override) return;
    
    static unsigned long lastControlTime = 0;
    unsigned long currentTime = millis();
    
    // Control at 2Hz
    if (currentTime - lastControlTime < 500) return;
    
    // Get prediction
    float predictedTurbidity = predictTurbidityWithFlow(
        sensorData.flow_rate, 
        sensorData.turbidity
    );
    
    // Enhanced control logic
    float error = TURBIDITY_TRIGGER - predictedTurbidity;
    
    // PID control
    predictiveControl.integralTerm += error;
    predictiveControl.integralTerm = constrain(
        predictiveControl.integralTerm, -100.0, 100.0
    );
    
    float derivative = error - predictiveControl.previousError;
    float controlOutput = 
        predictiveControl.servoKp * error +
        predictiveControl.servoKi * predictiveControl.integralTerm +
        predictiveControl.servoKd * derivative;
    
    // Convert to servo angle (0-90 degrees)
    int targetAngle = map(
        constrain(controlOutput, -TURBIDITY_TRIGGER, TURBIDITY_TRIGGER),
        -TURBIDITY_TRIGGER, TURBIDITY_TRIGGER,
        SERVO_CLOSED_ANGLE, SERVO_OPEN_ANGLE
    );
    
    // Add hysteresis to prevent servo chatter
    static int lastAngle = SERVO_CLOSED_ANGLE;
    if (abs(targetAngle - lastAngle) > 3) { // Only move if >3 degree change
        setServoAngle(targetAngle);
        lastAngle = targetAngle;
        
        char servoMsg[80];
        snprintf(servoMsg, sizeof(servoMsg),
                 "Predictive servo: Turbidity=%.1f, Predicted=%.1f, Angle=%d",
                 sensorData.turbidity, predictedTurbidity, targetAngle);
        debugLog(2, servoMsg);
    }
    
    predictiveControl.previousError = error;
    lastControlTime = currentTime;
}

// ==================== AUTOMATIC CONTROL ====================

void enhancedAutomaticControl() {
    if (systemStatus.system_mode != AUTOMATIC) return;
    
    // Validate sensor readings first
    if (!areSensorsValid()) {
        debugLog(2, "Skipping enhanced control - invalid sensor data");
        return;
    }
    
    // Update predictions
    updateTurbidityPrediction();
    
    // 1. Predictive servo control
    controlServoPredictive();
    
    // 2. Enhanced conductivity-based solenoid control  
    controlSolenoidsFromConductivity();
    
    // 3. Flow-based motor control with prediction
    controlMotorsFromFlowPredictive();
    
    // 4. Evaluate water quality with prediction
    evaluateWaterQualityPredictive();
    
    // 5. Update LED indicators with predictive status
    applyLEDState();
}

void controlMotorsFromFlowPredictive() {
    const unsigned long MOTOR_MIN_RUNTIME = 30000;
    static unsigned long motor1LastStart = 0;
    static unsigned long motor2LastStart = 0;
    
    unsigned long currentTime = millis();
    
    // Enhanced motor control with prediction
    if (!systemStatus.motor1_manual_override) {
        // Get flow prediction
        float predictedFlow = 0.0;
        AdaptivePredictor::PredictionResult result =
            flowPredictor.predict(sensorData.flow_rate);
        predictedFlow = result.value;
        if (isnan(predictedFlow) || isinf(predictedFlow)) {
            predictedFlow = sensorData.flow_rate; // Fallback
        }
        
        bool shouldRunMotor1 = 
            (sensorData.flow_rate >= 0.5 && sensorData.flow_rate <= 8.0) &&
            (predictedFlow <= 10.0) && // Ensure predicted flow is safe
            (sensorData.turbidity < TURBIDITY_MAX) &&
            (turbidityPredictor.getNextPrediction(30000) < TURBIDITY_MAX) && // Check 30s prediction
            (sensorData.water_level <= TANK_HIGH_THRESHOLD_PERCENT);
        
        if (shouldRunMotor1 && !systemStatus.motor1_running) {
            setMotorWithLED(MOTOR1_PIN, "MOTOR1", true);
            motor1LastStart = currentTime;
            
            char msg[80];
            snprintf(msg, sizeof(msg),
                     "Motor1 predictive start: Flow=%.1f, Predicted=%.1f L/min",
                     sensorData.flow_rate, predictedFlow);
            logSystemEvent(msg, 0, "AUTO");
        } else if (!shouldRunMotor1 && systemStatus.motor1_running && 
                  (currentTime - motor1LastStart) > MOTOR_MIN_RUNTIME) {
            digitalWrite(MOTOR1_PIN, LOW);
            systemStatus.motor1_running = false;
            logSystemEvent("Motor1 predictive stop", 0, "AUTO");
        }
    }
    
    // Motor 2 with quality prediction
    if (!systemStatus.motor2_manual_override) {
        // Predict TDS based on conductivity trend
        float predictedTDS = sensorData.tds + (condState.changeRate * 10); // 10-second prediction
        
        bool shouldRunMotor2 = 
            (sensorData.conductivity >= CONDUCTIVITY_MIN && 
            sensorData.conductivity <= CONDUCTIVITY_MAX) &&
            (predictedTDS >= TDS_MIN && predictedTDS <= TDS_MAX) &&
            (sensorData.water_level <= TANK_HIGH_THRESHOLD_PERCENT);
        
        if (shouldRunMotor2 && !systemStatus.motor2_running) {
            setMotorWithLED(MOTOR2_PIN, "MOTOR2", true);
            motor2LastStart = currentTime;
            
            char msg[80];
            snprintf(msg, sizeof(msg),
                     "Motor2 predictive start: TDS=%.1f, Predicted=%.1f ppm",
                     sensorData.tds, predictedTDS);
            logSystemEvent(msg, 0, "AUTO");
        } else if (!shouldRunMotor2 && systemStatus.motor2_running && 
                  (currentTime - motor2LastStart) > MOTOR_MIN_RUNTIME) {
            digitalWrite(MOTOR2_PIN, LOW);
            systemStatus.motor2_running = false;
            logSystemEvent("Motor2 predictive stop", 0, "AUTO");
        }
    }
}

void evaluateWaterQualityPredictive() {
    static unsigned long lastQualityCheck = 0;
    const int PREDICTION_THRESHOLD = 2; // Consecutive poor predictions
    const unsigned long QUALITY_CHECK_INTERVAL = 5000; // 5 seconds
    
    unsigned long currentTime = millis();
    
    if (currentTime - lastQualityCheck < QUALITY_CHECK_INTERVAL) return;
    
    // Get 30-second ahead prediction
    float predictedTurbidity30s = turbidityPredictor.getNextPrediction(30000);
    float predictedConductivity30s = sensorData.conductivity + 
                                    (condState.changeRate * 30);
    
    // Check if quality will degrade soon
    bool futurePoorQuality = 
        (predictedTurbidity30s > predictiveControl.turbidityCriticalThreshold) ||
        (predictedConductivity30s < CONDUCTIVITY_MIN * 0.8) ||
        (predictedConductivity30s > CONDUCTIVITY_MAX * 1.2);
    
    bool currentPoorQuality = 
        (sensorData.turbidity > TURBIDITY_TRIGGER) ||
        (sensorData.conductivity < CONDUCTIVITY_MIN) ||
        (sensorData.conductivity > CONDUCTIVITY_MAX);
    
    if (futurePoorQuality && turbidityPredictor.confidence > 0.6) {
        g_consecutivePoorPredictions++;
        
        char predMsg[120];
        snprintf(predMsg, sizeof(predMsg),
                 "PREDICTIVE ALERT: Turbidity in 30s: %.1f, Conductivity in 30s: %.1f",
                 predictedTurbidity30s, predictedConductivity30s);
        debugLog(1, predMsg);
        
        if (g_consecutivePoorPredictions >= PREDICTION_THRESHOLD && 
            !systemStatus.sequence_active && 
            !cleaningInProgress) {
            
            logSystemEvent("Predictive sequence triggered - Quality degradation predicted", 1, "PREDICT");
            
            // Schedule preventive action
            schedulePreventiveAction();
            g_consecutivePoorPredictions = 0;
        }
    } else {
        g_consecutivePoorPredictions = max(0, g_consecutivePoorPredictions - 1);
    }
    
    lastQualityCheck = currentTime;
}

void updatePredictiveLEDIndicators() {
    // LED3 shows predictive status
    if (systemStatus.emergency_state) {
        setRGBLED3(255, 0, 0); // Red - Emergency
    } else if (turbidityPredictor.isRisingTrend(0.3) && 
               turbidityPredictor.confidence > 0.5) {
        // Rising turbidity trend
        setRGBLED3(255, 165, 0); // Orange - Warning
        static bool blinkState = false;
        if (millis() % 1000 < 500) {
            setRGBLED3(255, 165, 0);
        } else {
            setRGBLED3(0, 0, 0);
        }
    } else if (cleaningInProgress) {
        setRGBLED3(0, 255, 255); // Cyan - Cleaning
    } else {
        // Normal operation with confidence indicator
        float qualityScore = calculateWaterQualityScore();
        float confidence = turbidityPredictor.confidence;
        
        if (qualityScore > 0.7 && confidence > 0.7) {
            setRGBLED3(0, 255, 0); // Green - Good quality, high confidence
        } else if (qualityScore > 0.7 && confidence <= 0.7) {
            setRGBLED3(0, 255, 0); // Dim green - Good quality, low confidence
        } else if (qualityScore > 0.4) {
            setRGBLED3(255, 255, 0); // Yellow - Fair quality
        } else {
            setRGBLED3(255, 0, 0); // Red - Poor quality
        }
    }
    
    // LED4 shows prediction confidence
    float confidence = turbidityPredictor.confidence;
    if (confidence > 0.8) {
        setRGBLED4(0, 255, 0); // Green - High confidence
    } else if (confidence > 0.5) {
        setRGBLED4(255, 255, 0); // Yellow - Medium confidence
    } else {
        setRGBLED4(255, 0, 0); // Red - Low confidence
    }
}

// ==================== PREDICTIVE SCHEDULING ====================

void schedulePreventiveAction() {
    if (scheduledActionCount >= 5) return; // Limit number of scheduled actions
    
    unsigned long actionTime = millis() + 30000; // Schedule 30 seconds ahead
    
    scheduledActions[scheduledActionCount] = {
        actionTime,
        "CLEANING",
        "Predicted quality degradation",
        turbidityPredictor.getNextPrediction(30000),
        predictiveControl.turbidityCriticalThreshold,
        false
    };
    
    scheduledActionCount++;
    
    char schedMsg[120];
    snprintf(schedMsg, sizeof(schedMsg),
             "Preventive action scheduled in 30s. Predicted turbidity: %.1f NTU",
             turbidityPredictor.getNextPrediction(30000));
    logSystemEvent(schedMsg, 1, "SCHEDULE");
}

void checkScheduledActions() {
    unsigned long currentTime = millis();
    
    for (int i = 0; i < scheduledActionCount; i++) {
        if (!scheduledActions[i].executed && 
            currentTime >= scheduledActions[i].scheduledTime) {
            
            // Execute scheduled action
            if (scheduledActions[i].actionType == "CLEANING") {
                debugLog(1, "Executing scheduled cleaning action");
                startCleaningSequence();
            }
            
            scheduledActions[i].executed = true;
            
            // Log execution
            char execMsg[120];
            snprintf(execMsg, sizeof(execMsg),
                     "Scheduled %s executed. Reason: %s",
                     scheduledActions[i].actionType.c_str(),
                     scheduledActions[i].reason.c_str());
            logSystemEvent(execMsg, 0, "SCHEDULE");
        }
    }
    
    // Clean up executed actions
    int newIndex = 0;
    for (int i = 0; i < scheduledActionCount; i++) {
        if (!scheduledActions[i].executed) {
            scheduledActions[newIndex++] = scheduledActions[i];
        }
    }
    scheduledActionCount = newIndex;
}

// ==================== ENHANCED DIAGNOSTICS ====================

void publishPredictiveDiagnostics() {
    if (!DEBUG_SERIAL || !DEBUG_SERIAL.availableForWrite()) return;
    
    DEBUG_SERIAL.print("PREDICTIVE_DIAG:");
    DEBUG_SERIAL.print(sensorData.turbidity, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(turbidityPredictor.predictedTurbidity, 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(turbidityPredictor.trendSlope, 2);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(turbidityPredictor.confidence, 2);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(turbidityPredictor.getNextPrediction(5000), 1);
    DEBUG_SERIAL.print(",");
    DEBUG_SERIAL.print(predictiveControl.integralTerm, 2);
    DEBUG_SERIAL.println();
}

// ==================== EMERGENCY PREDICTIVE OVERRIDE ====================

void emergencyPredictiveOverride() {
    // Check if turbidity is rising dangerously fast
    if (turbidityPredictor.isRisingTrend(2.0) && // Very fast rise: 2 NTU/s
        turbidityPredictor.confidence > 0.7 &&
        sensorData.turbidity > 30.0) {
        
        logSystemEvent("EMERGENCY: Rapid turbidity rise detected!", 3, "PREDICT");
        
        // Immediate emergency actions
        setServoAngle(SERVO_CLOSED_ANGLE);
        digitalWrite(MOTOR1_PIN, LOW);
        digitalWrite(MOTOR2_PIN, LOW);
        
        systemStatus.motor1_running = false;
        systemStatus.motor2_running = false;
        
        // Flash emergency LED pattern
        static bool emergencyBlink = false;
        emergencyBlink = !emergencyBlink;
        if (emergencyBlink) {
            setRGBLED3(255, 0, 0);
            setRGBLED4(255, 0, 0);
        } else {
            setRGBLED3(0, 0, 0);
            setRGBLED4(0, 0, 0);
        }
        
        // Send emergency serial alert
        if (DEBUG_SERIAL && DEBUG_SERIAL.availableForWrite()) {
            DEBUG_SERIAL.println("EMERGENCY_PREDICTIVE_OVERRIDE");
        }
    }
}

// ==================== PIN MANAGEMENT FUNCTIONS ====================

void updateLogicalState(const char* name, bool state) {
    int idx = findPinIndex(name);
    if (idx >= 0) {
        pinLogicalStates[idx] = state;
    }
}

bool getLogicalState(const char* name) {
    int idx = findPinIndex(name);
    return (idx >= 0) ? pinLogicalStates[idx] : false;
}

bool getPinStateByName(const String& name) {
    int idx = findPinIndex(name.c_str());
    if (idx < 0) return false;
    
    const PinEntry& pin = kPins[idx];
    
    // Read actual hardware state
    bool hwState = (digitalRead(pin.pin) == HIGH);
    
    // Convert to logical state considering activeLow
    return pin.activeLow ? !hwState : hwState;
}

void getPinInfo(const String& name) {
    int idx = findPinIndex(name.c_str());
    if (idx < 0) {
        DEBUG_SERIAL.print("Unknown pin: ");
        DEBUG_SERIAL.println(name);
        return;
    }
    
    const PinEntry& pin = kPins[idx];
    bool logicalState = getPinStateByName(name);
    
    DEBUG_SERIAL.print("Pin ");
    DEBUG_SERIAL.print(pin.name);
    DEBUG_SERIAL.print(" (");
    DEBUG_SERIAL.print(pin.pin);
    DEBUG_SERIAL.print(") - ");
    DEBUG_SERIAL.print(pin.type);
    DEBUG_SERIAL.print(" - ");
    DEBUG_SERIAL.print(pin.description);
    DEBUG_SERIAL.print(" - Active ");
    DEBUG_SERIAL.print(pin.activeLow ? "LOW" : "HIGH");
    DEBUG_SERIAL.print(" - State: ");
    DEBUG_SERIAL.println(logicalState ? "ON" : "OFF");
}

void listAllPins() {
    DEBUG_SERIAL.println("=== PIN CONFIGURATION ===");
    for (int i = 0; i < PIN_COUNT; i++) {
        const PinEntry& pin = kPins[i];
        bool state = getPinStateByName(String(pin.name));
        
        DEBUG_SERIAL.print(i + 1);
        DEBUG_SERIAL.print(". ");
        DEBUG_SERIAL.print(pin.name);
        DEBUG_SERIAL.print(" (Pin ");
        DEBUG_SERIAL.print(pin.pin);
        DEBUG_SERIAL.print(") - ");
        DEBUG_SERIAL.print(pin.type);
        DEBUG_SERIAL.print(" - ");
        DEBUG_SERIAL.print(state ? "ON" : "OFF");
        DEBUG_SERIAL.print(" - ");
        DEBUG_SERIAL.println(pin.description);
    }
    DEBUG_SERIAL.println("========================");
}

// ==================== MAIN LOOP ====================

void loop() {
    unsigned long loopStartTime = millis();
    static unsigned long lastStatusPublish = 0;
    static unsigned long lastConnectionCheck = 0;
    static unsigned long lastEfficiencyUpdate = 0;

    // On a cold power-up Linux RouterBridge starts after the MCU. Keep
    // registering until it is available instead of giving up after setup().
    ensureBridgeTransport();

    if (loopStartTime >= MCU_RESTART_INTERVAL_MS) {
        logSystemEvent("Scheduled 24-hour MCU restart", 0, "SYSTEM");
        restartMCU();
        return;
    }
    
    // Handle millis() overflow
    if (loopStartTime < lastConnectionCheck) {
        lastConnectionCheck = loopStartTime;
        lastStatusPublish = loopStartTime;
        lastSensorReadTime = loopStartTime;
        lastFlowCalcTime = loopStartTime;
        lastFlowTime = loopStartTime;
        cleaningStartTime = loopStartTime;
        lastEfficiencyUpdate = loopStartTime;
    }
    
    systemStatus.uptime = millis();
    updateGreywaterProcessSupervisor();
    if (millis() - lastConnectivityPublish >= 5000) {
        lastConnectivityPublish = millis();
        publishConnectivityStatus();
    }

    
    // 1. Connection & Communication Management
    if (millis() - lastConnectionCheck >= 1000) {
        checkSerialConnection();
        lastConnectionCheck = millis();
    }
    
    // Always accept an emergency reset/status command, even while outputs are
    // latched safe. Communication itself never owns an actuator.
    handleSerialCommunication();
    processPendingBridgeCommand();
    pollDppReader();

    // 2. System Health & Emergency Check (Highest Priority)
    handleEmergency();
    if (systemStatus.emergency_state) {
        setProcessLED("EMERGENCY_STOP");
        if (millis() - lastStatusPublish >= STATUS_PUBLISH_INTERVAL) {
            publishSensorData();
            publishSystemStatus();
            publishProcessSupervisorStatus();
            lastStatusPublish = millis();
        }
        applyLEDState();
        delay(MIN_LOOP_TIME_MS);
        return;
    }

    // 3. Read Sensors with timing control
    if (millis() - lastSensorReadTime >= SENSOR_READ_INTERVAL) {
        readAllSensors();
        lastSensorReadTime = millis();

        // Keep sensor acquisition and safety decisions at 1 Hz, but cap the
        // synchronous MCU-to-Linux notification stream. RouterBridge can block
        // the sketch when its consumer queue is full; five-second telemetry is
        // sufficient for the dashboard and leaves ample queue headroom.
        if (millis() - lastPublishTime >= DATA_PUBLISH_INTERVAL) {
            publishSensorData();
            publishWaterQualityDiagnostics();
            lastPublishTime = millis();
        }
    }

    // 5. Determine System Priority
    updateCommissioningCheck();
    if (bootSelfStartPending && bootSelfTestComplete &&
        !commissioningActive && !systemStatus.emergency_state) {
        bootSelfStartPending = false;
        startSequence();
        String bootStatus = "BOOT_SELF_START:ACTIVE";
        Bridge.notify("on_mcu_line", bootStatus);
        DEBUG_SERIAL.println(bootStatus);
    }
    // Continuous monitoring owns the idle servo sampler and performs the
    // flow/quality hand-off before priority selection for this loop.
    updateContinuousServoMonitoring();
    determineSystemPriority();
  
    // 7. Automated Cleaning Sequence
    // The normal incoming-flow path owns the reviewed operational sequence.
    // Cleaning remains an explicit/quality action and cannot replace it.
    
    // Check cleaning sequence conditions
    if (cleaningInProgress && (millis() - lastFlowTime > FLOW_TIMEOUT)) {
        cleaningInProgress = false;
        stopCleaningSequence();
        setProcessLED("SYSTEM_READY");
    }
    
    if (cleaningInProgress && (millis() - cleaningStartTime > CLEANING_DURATION)) {
        cleaningInProgress = false;
        systemStatus.cleaning_sequence_count++;
        restartCleaningSequence();
    }

    // 8. Priority-Based Actions
    switch (systemStatus.current_priority) {
        case PRIORITY_EMERGENCY:
            handleEmergency();
            break;

        case PRIORITY_MANUAL_OVERRIDE:
            break;
            
        case PRIORITY_SENSOR_TRIGGERS:
            if (systemStatus.system_mode == AUTOMATIC && !cleaningInProgress) {
                if (sensorData.flow_rate > FLOW_RATE_THRESHOLD &&
                    !systemStatus.sequence_active) {
                    startSequence();
                } else {
                    evaluateWaterQualityTriggers();
                }
            }
            break;
            
        case PRIORITY_ACTIVE_SEQUENCE:
            if (commissioningActive) {
                // Commissioning advances above; no other writer may touch outputs.
            } else if (cleaningInProgress) {
                updateCleaningSequence();
            } else if (systemStatus.sequence_active) {
                updateSequence();
            }
            break;
            
        case PRIORITY_PROGRESSIVE_CYCLE:
            updateProgressiveCycle();
            break;
            
        default:  // PRIORITY_ROUTINE_CONTROLS
            if (!cleaningInProgress) {
                switch(systemStatus.system_mode) {
                    case AUTOMATIC:
                        updateSensorTrends();
                        break;
                    case SEMI_AUTO:
                        // Semi-automatic control - mix of auto and manual
                        automaticSensorBasedControl();
                        break;
                    case MANUAL:
                        // Manual mode - only process explicit commands
                        break;
                    case MAINTENANCE:
                        // Maintenance mode - limited automated control
                        monitorSystemHealth();
                        break;
                }
            }
            break;
    }

    // 9. Maintenance & Monitoring Tasks
    if (millis() - lastFlowCalcTime >= FLOW_CALC_INTERVAL) {
        calculateAndPublishFlowVolume();
        lastFlowCalcTime = millis();
    }
    
    // 10. Efficiency Calculation
    if (millis() - lastEfficiencyUpdate >= 30000) {
        calculateCycleEfficiency();
        lastEfficiencyUpdate = millis();
    }
    
    // 11. Periodic Status Publishing
    if (millis() - lastStatusPublish >= STATUS_PUBLISH_INTERVAL) {
        publishSystemStatus();
        publishSequenceStatus(cleaningInProgress, systemStatus.cleaning_sequence_count);
        publishCycleStatus();
        publishProcessSupervisorStatus();
        lastStatusPublish = millis();
    }
    
    // 12. Watchdog & System Monitoring
    updateSystemWatchdog();
    monitorSystemHealth();
    
    // Update LED patterns with the new engine
    applyLEDState();
    
    if (systemStatus.current_priority == PRIORITY_ROUTINE_CONTROLS && sensorInputsEnabled()) {
        updateAutonomousEngine();
    }
  
    // 13. Timing Control & Performance Monitoring
    unsigned long loopTime = millis() - loopStartTime;
    systemStatus.loop_time_ms = loopTime;
    
    if (loopTime > MAX_LOOP_TIME_MS) {
        logSystemEvent("Loop time exceeded: " + String(loopTime) + "ms", 1, "PERF");
    }
    
    if (loopTime < MIN_LOOP_TIME_MS) {
        delay(MIN_LOOP_TIME_MS - loopTime);
    }

    if (systemStatus.system_mode == AUTOMATIC && sensorInputsEnabled() &&
        systemStatus.current_priority == PRIORITY_ROUTINE_CONTROLS) {
        updateTurbidityPrediction();
        checkScheduledActions();
        enhancedAutomaticControl();
    }
  
    // predictive diagnostics publishing
    static unsigned long lastPredDiagTime = 0;
    if (millis() - lastPredDiagTime > 2000) { // Every 2 seconds
        publishPredictiveDiagnostics();
        lastPredDiagTime = millis();
    }
    
    // Completed processes stay idle until a validated sensor event or an
    // explicit scheduler command starts the next sequence.
}

// ==================== AUTONOMOUS ENGINE IMPLEMENTATION ====================
struct AutonomousEngine {
    float filterHealth = 100.0;
    float foulingIndex = 0.0;
    float volumeAtLastClean = 0.0;
    float lastFoulingVolume = 0.0;
    unsigned long lastFilterEval = 0;
    unsigned long lastBackwash = 0;
    int backwashCount = 0;
    int sensorFaultStreak[6] = {0,0,0,0,0,0};
    float lastGoodValue[6] = {0,0,0,0,0,0};
    int recoveryAttempts = 0;
    unsigned long lastDiagTime = 0;
    float performanceScore = 1.0;
    unsigned long lastTuneTime = 0;
    bool initialized = false;
};

AutonomousEngine autoEngine;

void updateAutonomousEngine() {
    if (!autoEngine.initialized) {
        autoEngine.volumeAtLastClean = accumulatedFlowVolume;
        autoEngine.lastFoulingVolume = accumulatedFlowVolume;
        autoEngine.lastFilterEval = millis();
        autoEngine.initialized = true;
        logSystemEvent("Autonomous engine online", 0, "AUTON");
    }
    autonomousSelfDiagnostics();
    autonomousModeManagement();
    autonomousFilterOptimization();
    autonomousSelfTuning();
}

void autonomousSelfDiagnostics() {
    unsigned long now = millis();
    if (now - autoEngine.lastDiagTime < 1000) return;
    autoEngine.lastDiagTime = now;

    float vals[6] = {
        sensorData.flow_rate, sensorData.temperature, sensorData.conductivity,
        sensorData.turbidity, sensorData.tds, (float)sensorData.water_level
    };
    const float lo[6] = {0.0,  -5.0,   0.0,  TURBIDITY_MIN, 0.0,    0.0};
    const float hi[6] = {20.0, 100.0, 2000.0, 1000.0,      5000.0, 100.0};

    for (int i = 0; i < 6; i++) {
        bool faulty = isnan_custom(vals[i]) || vals[i] < lo[i] || vals[i] > hi[i];
        if (faulty) autoEngine.sensorFaultStreak[i]++;
        else {
            autoEngine.sensorFaultStreak[i] = 0;
            autoEngine.lastGoodValue[i] = vals[i];
        }
    }
    autonomousSensorRecovery();
}

void autonomousSensorRecovery() {
    const char* names[6] = {"flow","temp","cond","turb","tds","level"};
    bool anyPersistent = false;

    for (int i = 0; i < 6; i++) {
        if (autoEngine.sensorFaultStreak[i] == 3) {
            char msg[80];
            snprintf(msg, sizeof(msg), "Sensor %s faulty - holding last good value %.1f", names[i], autoEngine.lastGoodValue[i]);
            logSystemEvent(msg, 1, "AUTON");
        }
        if (autoEngine.sensorFaultStreak[i] >= 10) anyPersistent = true;
    }

    if (anyPersistent && autoEngine.recoveryAttempts < 3) {
        autoEngine.recoveryAttempts++;
        logSystemEvent("Autonomous recovery: recalibrating sensors", 1, "AUTON");
        calibrateSensors();
        for (int i = 0; i < 6; i++) autoEngine.sensorFaultStreak[i] = 0;
    } else if (anyPersistent && autoEngine.recoveryAttempts >= 3) {
        if (!systemStatus.emergency_state) {
            systemStatus.emergency_state = true;
            systemStatus.last_error = "Sensor fault: autonomous recovery exhausted";
            logSystemEvent("FAIL-SAFE: persistent sensor fault", 2, "AUTON");
        }
    }

    bool allHealthy = true;
    for (int i = 0; i < 6; i++) if (autoEngine.sensorFaultStreak[i] > 0) allHealthy = false;
    if (allHealthy && autoEngine.recoveryAttempts > 0) autoEngine.recoveryAttempts = 0;
}

void autonomousModeManagement() {
    static unsigned long maintenanceEntered = 0;
    if (systemStatus.system_mode == MAINTENANCE) {
        if (maintenanceEntered == 0) maintenanceEntered = millis();
        if (areSensorsValid() && (millis() - maintenanceEntered > 600000UL)) {
            systemStatus.system_mode = AUTOMATIC;
            maintenanceEntered = 0;
            logSystemEvent("Autonomous return to AUTOMATIC from MAINTENANCE", 0, "AUTON");
        }
    } else {
        maintenanceEntered = 0;
    }

    if (systemStatus.emergency_state && areSensorsValid() && autoEngine.recoveryAttempts == 0) {
        static unsigned long stableSince = 0;
        if (stableSince == 0) stableSince = millis();
        if (millis() - stableSince > 15000UL) {
            systemStatus.emergency_state = false;
            systemStatus.system_state = NORMAL;
            stableSince = 0;
            logSystemEvent("Autonomous emergency self-clear", 0, "AUTON");
        }
    }
}

float computeFilterHealth() {
    float incrementalVolume = max(0.0f, accumulatedFlowVolume - autoEngine.lastFoulingVolume);
    autoEngine.lastFoulingVolume = accumulatedFlowVolume;
    float turbLoad = constrain(sensorData.turbidity / TURBIDITY_TRIGGER, 0.0, 4.0);
    autoEngine.foulingIndex += incrementalVolume * (0.5f + turbLoad) * 0.0001f;
    autoEngine.foulingIndex = constrain(autoEngine.foulingIndex, 0.0, 100.0);
    autoEngine.filterHealth = constrain(100.0 - autoEngine.foulingIndex, 0.0, 100.0);
    return autoEngine.filterHealth;
}

void autonomousFilterOptimization() {
    unsigned long now = millis();
    if (now - autoEngine.lastFilterEval < 5000) return;
    autoEngine.lastFilterEval = now;
    float health = computeFilterHealth();
    bool turbidityRising = turbidityPredictor.isRisingTrend(0.2) && turbidityPredictor.confidence > 0.5;
    float predicted30s = turbidityPredictor.getNextPrediction(30000);
    bool needBackwash = (health <= 25.0) || (predicted30s > TURBIDITY_TRIGGER && turbidityRising) || (sensorData.turbidity > TURBIDITY_TRIGGER * 1.5);
    if (needBackwash && !cleaningInProgress && !systemStatus.emergency_state) {
        autoEngine.backwashCount++;
        autoEngine.lastBackwash = now;
        autoEngine.volumeAtLastClean = accumulatedFlowVolume;
        autoEngine.lastFoulingVolume = accumulatedFlowVolume;
        autoEngine.foulingIndex *= 0.15;
        char msg[110];
        snprintf(msg, sizeof(msg), "Autonomous backwash #%d: health=%.0f%%, turb=%.1f, pred30s=%.1f", autoEngine.backwashCount, health, sensorData.turbidity, predicted30s);
        logSystemEvent(msg, 1, "AUTON");
        cleaningInProgress = true;
        cleaningStartTime = now;
        startCleaningSequence();
        setProcessLED("CLEANING_START");
    }
}

void autonomousSelfTuning() {
    unsigned long now = millis();
    if (now - autoEngine.lastTuneTime < 60000UL) return;
    autoEngine.lastTuneTime = now;
    float q = calculateWaterQualityScore();
    autoEngine.performanceScore = 0.8 * autoEngine.performanceScore + 0.2 * q;
    // Observe performance, but never alter reviewed safety thresholds from
    // unlabelled operational data.
}
