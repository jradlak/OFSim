#pragma once

#include <exception>
#include <functional>

#include "ProgramRunner.h"

namespace ofsim_events
{
class EventProcessor;
}

namespace ofsim_simulation
{
enum class SimulationMode
{
    WAITING_FOR_BEGIN,
    WAITING_FOR_BEGIN_MANUAL_CONTROL,
    STANDARD_SIMULATION,
    MANUAL_CONTROL,
    TRAJECTORY_PREDICTION,
    PRESENTATION_MODE,
    DIAGNOSTICS_MODE,
    STOPPING,
    FINISHED
};

class SimulationLifecycle
{
public:
    explicit SimulationLifecycle(ofsim_events::EventProcessor& events) : events(events) {}

    SimulationMode mode() const
    {
        return currentMode;
    }
    void setMode(SimulationMode mode)
    {
        currentMode = mode;
    }
    void enterView(SimulationMode mode);
    void leaveView();

    bool canStartProgram() const;
    void startProgram(std::function<void()> work, std::function<void()> stop);

    // A request returns true when it enters STOPPING.
    bool stop();
    bool switchControlMode();
    bool close();
    void update(const std::function<void(std::exception_ptr)>& onProgramCollected,
                const std::function<void(SimulationMode)>& onStopped);

private:
    bool isManualControl() const;
    bool requestStop(SimulationMode nextMode);

    ofsim_events::EventProcessor& events;
    SimulationMode currentMode{SimulationMode::WAITING_FOR_BEGIN};
    SimulationMode returnMode{SimulationMode::WAITING_FOR_BEGIN};
    SimulationMode modeAfterStop{SimulationMode::WAITING_FOR_BEGIN};
    ProgramRunner runner;
};
} // namespace ofsim_simulation
