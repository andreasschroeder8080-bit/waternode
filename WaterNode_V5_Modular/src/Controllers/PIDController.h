#ifndef PIDCONTROLLER_H
#define PIDCONTROLLER_H

#include <Arduino.h>
#include "../Config/Types.h"

/**
 * @brief PID Controller for automated control systems
 * 
 * Implements a Proportional-Integral-Derivative controller
 * for precise automated control of pH, EC, temperature, etc.
 */
class PIDController {
public:
    /**
     * Constructor - initializes with default PID values
     */
    PIDController();
    
    /**
     * Set PID tuning parameters
     * @param kp Proportional gain
     * @param ki Integral gain
     * @param kd Derivative gain
     */
    void setTunings(float kp, float ki, float kd);
    
    /**
     * Set target value and tolerance
     * @param target Desired setpoint
     * @param tolerance Acceptable deviation from target
     */
    void setTarget(float target, float tolerance = 0.1);
    
    /**
     * Enable PID controller
     */
    void enable();
    
    /**
     * Disable PID controller
     */
    void disable();
    
    /**
     * Reset PID controller (clear integral and error history)
     */
    void reset();
    
    /**
     * Compute PID output
     * @param input Current process variable value
     * @return Control output value
     */
    float compute(float input);
    
    /**
     * Check if controller is enabled
     * @return true if enabled
     */
    bool isEnabled();
    
    /**
     * Get current PID state
     * @return PIDState structure with all values
     */
    PIDState getState();
    
private:
    PIDState state;
};

#endif // PIDCONTROLLER_H
