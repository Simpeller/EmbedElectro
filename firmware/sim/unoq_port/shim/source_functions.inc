// Extracted unmodified from pinned sketch SHA-256 6b5544e1d8f4afa29fd3bbfbdd75c037348512894afc0d77c18621bb78bb29e3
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

void execute_original_boot_branch() {
if (bootSelfStartPending && bootSelfTestComplete &&
        !commissioningActive && !systemStatus.emergency_state) {
        bootSelfStartPending = false;
        startSequence();
        String bootStatus = "BOOT_SELF_START:ACTIVE";
        Bridge.notify("on_mcu_line", bootStatus);
        DEBUG_SERIAL.println(bootStatus);
    }
}
