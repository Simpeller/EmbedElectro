/* HOST-ONLY behavioral test: compiles selected, unmodified UNO Q sketch
 * functions extracted by run_reference_sim.py against fake GPIO/time.
 * Reproducing an unsafe ON transition is a finding, NOT a valid port.
 */
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>

struct String : std::string {
    using std::string::string;
    String(const std::string &s) : std::string(s) {}
    String(int n) : std::string(std::to_string(n)) {}
    String(float n, int decimals) : std::string([&] {
        std::ostringstream os;
        os.setf(std::ios::fixed);
        os.precision(decimals);
        os << n;
        return os.str();
    }()) {}
};
static unsigned long clock_ms;
static unsigned long millis() { return clock_ms; }
static constexpr int LOW = 0, HIGH = 1;
static constexpr int MOTOR1_PIN=4, MOTOR2_PIN=7, MOTOR3_PIN=8;
static constexpr int SOLENOID1_PIN=12, SOLENOID2_PIN=13;
static constexpr int SERVO_CLOSED_ANGLE=0, SERVO_OPEN_ANGLE=90;
static constexpr int SERVO_ACTION_DURATION=30000, MOTOR1_RUN_DURATION=60000;
static constexpr int MOTOR2_RUN_DURATION=60000, MOTOR3_RUN_DURATION=180000;
static int pins[32]={};
static int servo_angle;
static void digitalWrite(int pin, int level) { assert(pin>=0 && pin<32); pins[pin]=level; }
static void setServoAngle(int angle) { servo_angle=angle; }
static void setRGBLED3(int,int,int) {}
static void setRGBLED4(int,int,int) {}
static void logSystemEvent(const String &, int = 0, const String & = "SYSTEM") {}
static void debugLog(int,const String &) {}
static void beginDppCycleTracking() {}
static void publishDppWashEvent(const String &) {}
static void resetSequence();

enum { AUTOMATIC=1, NORMAL=0, EMERGENCY=3 };
enum { SEQ_IDLE=0, SEQ_SERVO_ACTIVE, SEQ_MOTOR1_ACTIVE, SEQ_MOTOR2_ACTIVE, SEQ_MOTOR3_ACTIVE };
struct {
    bool emergency_state=false, sequence_active=false, sequence_paused=false;
    bool motor1_running=false, motor2_running=false, motor3_running=false;
    bool solenoid1_status=false, solenoid2_status=false, servo_state=false;
    int system_state=NORMAL, sequence_state=SEQ_IDLE, system_mode=AUTOMATIC;
    unsigned long sequence_pause_time=0;
    int cleaning_sequence_count=0;
} systemStatus;
struct { float turbidity=0, flow_rate=0, conductivity=0, temperature=20;
         int water_level=50; } sensorData;
struct { String action; float turbidity_predicted=0; } processState;
static bool cleaningInProgress=false, commissioningActive=false;
static bool bootSelfStartPending=true, bootSelfTestComplete=false;
static bool manualEmergencyLatched=false;
static unsigned long commissioningStepStarted=0, sequenceStartTime=0, cleaningStartTime=0;
static unsigned commissioningStep=0;
static bool inputs_enabled=true;
static unsigned validity_mask=0;
static bool sensorInputsEnabled() { return inputs_enabled; }
static bool sensorChannelValid(unsigned bit) { return (validity_mask & bit)!=0; }
static void resetSequence() { systemStatus.sequence_active=false; systemStatus.sequence_state=SEQ_IDLE; }
struct MockSerial { void println(const String &) {} } DEBUG_SERIAL;
struct MockBridge { void notify(const char *, const String &) {} } Bridge;

// Each function below is extracted verbatim from the checked SHA-256 sketch.
#include "shim/source_functions.inc"

int main() {
    startCommissioningCheck();
    assert(commissioningActive);
    for (int step=1; step<=6; ++step) {
        clock_ms+=500;
        updateCommissioningCheck();
        const int output = step<=3 ? (step==1?MOTOR1_PIN:step==2?MOTOR2_PIN:MOTOR3_PIN) :
                           (step==4?SOLENOID1_PIN:SOLENOID2_PIN);
        if (step<=5) assert(pins[output]==HIGH);
        if (step==6) assert(servo_angle==SERVO_OPEN_ANGLE);
    }
    clock_ms+=500;
    updateCommissioningCheck();
    assert(bootSelfTestComplete && !commissioningActive);
    execute_original_boot_branch();
    assert(systemStatus.sequence_active && servo_angle==SERVO_OPEN_ANGLE);
    clock_ms+=SERVO_ACTION_DURATION;
    updateSequence();
    assert(pins[MOTOR1_PIN]==HIGH && pins[SOLENOID1_PIN]==HIGH && validity_mask==0);
    std::cout << "REPRO: unauthorised commissioning pulses then boot sequence starts pump without flow\n";

    // A command may set emergency_state before handleEmergency() runs. The
    // original handler only writes OFF on the false->true transition.
    manualEmergencyLatched=true;
    systemStatus.emergency_state=true;
    digitalWrite(MOTOR1_PIN,HIGH);
    handleEmergency();
    assert(pins[MOTOR1_PIN]==HIGH);
    std::cout << "REPRO: already-latched emergency does not revoke a later direct ON command\n";

    digitalWrite(MOTOR1_PIN,HIGH);
    cleaningInProgress=false; // loop clears flag BEFORE calling stopCleaningSequence()
    stopCleaningSequence();
    assert(pins[MOTOR1_PIN]==HIGH);
    std::cout << "REPRO: cleaning stop returns early after caller clears cleaningInProgress\n";

    digitalWrite(MOTOR1_PIN,LOW);
    digitalWrite(MOTOR2_PIN,LOW);
    cleaningInProgress=false;
    const int n=systemStatus.cleaning_sequence_count;
    restartCleaningSequence();
    assert(systemStatus.cleaning_sequence_count==n+1 && cleaningInProgress);
    assert(pins[MOTOR1_PIN]==LOW && pins[MOTOR2_PIN]==LOW);
    std::cout << "REPRO: restartCleaningSequence skips starting both motors\n";
    std::cout << "PASS: 4 source-derived unsafe transitions reproduced; host GPIO only\n";
}
