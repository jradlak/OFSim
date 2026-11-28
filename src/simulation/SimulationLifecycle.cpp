#include "SimulationLifecycle.h"

#include <utility>

#include "../infrastructure/EventProcessor.h"

using namespace ofsim_simulation;

void SimulationLifecycle::enterView(SimulationMode mode)
{
    returnMode = currentMode;
    currentMode = mode;
}

void SimulationLifecycle::leaveView()
{
    currentMode = returnMode;
}

bool SimulationLifecycle::canStartProgram() const
{
    return currentMode == SimulationMode::WAITING_FOR_BEGIN && !runner.active();
}

void SimulationLifecycle::startProgram(std::function<void()> work, std::function<void()> stop)
{
    runner.start(std::move(work), std::move(stop));
    currentMode = SimulationMode::STANDARD_SIMULATION;
}

bool SimulationLifecycle::stop()
{
    return requestStop(isManualControl() ? SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL
                                         : SimulationMode::WAITING_FOR_BEGIN);
}

bool SimulationLifecycle::switchControlMode()
{
    return requestStop(isManualControl() ? SimulationMode::WAITING_FOR_BEGIN
                                         : SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL);
}

bool SimulationLifecycle::close()
{
    if (currentMode == SimulationMode::STOPPING)
    {
        modeAfterStop = SimulationMode::FINISHED;
        return false;
    }

    return requestStop(SimulationMode::FINISHED);
}

void SimulationLifecycle::update(const std::function<void(std::exception_ptr)>& onProgramCollected,
                                 const std::function<void(SimulationMode)>& onStopped)
{
    if (runner.poll())
    {
        auto error = runner.error();
        if (error)
            stop();
        onProgramCollected(error);
    }

    if (currentMode != SimulationMode::STOPPING || runner.active())
        return;

    onStopped(modeAfterStop);
    currentMode = modeAfterStop;
    if (currentMode != SimulationMode::FINISHED)
        returnMode = currentMode;
}

bool SimulationLifecycle::isManualControl() const
{
    auto mode = currentMode;
    if (mode == SimulationMode::TRAJECTORY_PREDICTION || mode == SimulationMode::PRESENTATION_MODE)
        mode = returnMode;

    return mode == SimulationMode::MANUAL_CONTROL ||
           mode == SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL;
}

bool SimulationLifecycle::requestStop(SimulationMode nextMode)
{
    if (currentMode == SimulationMode::STOPPING || currentMode == SimulationMode::FINISHED)
        return false;

    modeAfterStop = nextMode;
    currentMode = SimulationMode::STOPPING;
    events.endCommandRun();
    runner.requestStop();
    return true;
}
