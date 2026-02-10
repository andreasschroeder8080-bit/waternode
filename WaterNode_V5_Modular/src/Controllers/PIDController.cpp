#include "PIDController.h"

PIDController::PIDController() {
    state.kp = 1.0;
    state.ki = 0.1;
    state.kd = 0.05;
    state.target = 0.0;
    state.tolerance = 0.1;
    state.integral = 0.0;
    state.lastError = 0.0;
    state.lastUpdate = 0;
    state.enabled = false;
}

void PIDController::setTunings(float kp, float ki, float kd) {
    state.kp = kp;
    state.ki = ki;
    state.kd = kd;
}

void PIDController::setTarget(float target, float tolerance) {
    state.target = target;
    state.tolerance = tolerance;
}

void PIDController::enable() {
    state.enabled = true;
}

void PIDController::disable() {
    state.enabled = false;
}

void PIDController::reset() {
    state.integral = 0;
    state.lastError = 0;
    state.lastUpdate = millis();
}

float PIDController::compute(float input) {
    if (!state.enabled) return 0;
    
    unsigned long now = millis();
    float dt = (now - state.lastUpdate) / 1000.0;
    
    if (dt <= 0) return 0;
    
    // Calculate error
    float error = state.target - input;
    
    // Check if within tolerance
    if (abs(error) < state.tolerance) {
        return 0;
    }
    
    // Proportional term
    float pTerm = state.kp * error;
    
    // Integral term with anti-windup
    state.integral += error * dt;
    if (state.integral > 100.0) state.integral = 100.0;
    if (state.integral < -100.0) state.integral = -100.0;
    float iTerm = state.ki * state.integral;
    
    // Derivative term
    float derivative = (error - state.lastError) / dt;
    float dTerm = state.kd * derivative;
    
    // Calculate output
    float output = pTerm + iTerm + dTerm;
    
    // Update state
    state.lastError = error;
    state.lastUpdate = now;
    
    return output;
}

bool PIDController::isEnabled() {
    return state.enabled;
}

PIDState PIDController::getState() {
    return state;
}
