#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>

#include "../src/infrastructure/EventProcessor.h"
#include "../src/physics/PhysicsSolver.h"
#include "../src/simulation/SimulationLifecycle.h"

namespace
{
using namespace std::chrono_literals;
using ofsim_simulation::SimulationLifecycle;
using ofsim_simulation::SimulationMode;

class SimulationLifecycleTests : public testing::Test
{
protected:
    struct TestEvents : ofsim_events::EventProcessor
    {
    };

    TestEvents events;
    int stopRequests{0};
    int collections{0};
    int completions{0};
    int collectionsAtStop{0};
    std::exception_ptr programError;
    SimulationMode stopDestination{SimulationMode::STOPPING};
    SimulationLifecycle lifecycle{events};

    void update()
    {
        lifecycle.update(
            [this](std::exception_ptr error)
            {
                ++collections;
                programError = error;
            },
            [this](SimulationMode nextMode)
            {
                ++completions;
                collectionsAtStop = collections;
                stopDestination = nextMode;
            });
    }

    bool collect(int expectedCollections)
    {
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (std::chrono::steady_clock::now() < deadline)
        {
            update();
            if (collections == expectedCollections)
                return true;
            std::this_thread::sleep_for(1ms);
        }
        return false;
    }
};

TEST_F(SimulationLifecycleTests, StopRejectsCommandsBeforeWaitingForTheWorker)
{
    const auto runId = events.beginCommandRun();
    events.setThrustMagnitude(runId, 0.3);
    ofsim_world::RocketPhysicalProperties properties{};
    properties.position = dvec3(0.0, SolarSystemConstants::earthRadiusKm + 1.0, 0.0);
    ofsim_math_and_physics::PhysicsSolver physics(properties, ofsim_world::planet,
                                                  SolarSystemConstants::earthRadiusKm, 12);

    std::promise<void> release;
    auto gate = release.get_future().share();
    lifecycle.startProgram([gate] { gate.wait(); },
                           [&]
                           {
                               ++stopRequests;
                               events.setThrustMagnitude(runId, 0.7);
                           });

    EXPECT_TRUE(lifecycle.stop());
    EXPECT_FALSE(lifecycle.stop());
    EXPECT_EQ(stopRequests, 1);
    EXPECT_EQ(lifecycle.mode(), SimulationMode::STOPPING);
    EXPECT_FALSE(lifecycle.canStartProgram());
    update();
    EXPECT_EQ(completions, 0);
    events.applyCommands(physics, 0);
    EXPECT_TRUE(events.getCommandHistory().empty());

    release.set_value();
    ASSERT_TRUE(collect(1));
    EXPECT_EQ(collectionsAtStop, 1);
    EXPECT_EQ(stopDestination, SimulationMode::WAITING_FOR_BEGIN);
    EXPECT_TRUE(lifecycle.canStartProgram());
    update();
    EXPECT_EQ(completions, 1);
}

TEST_F(SimulationLifecycleTests, ControlModeChangeWaitsForTheWorker)
{
    std::promise<void> release;
    auto gate = release.get_future().share();
    lifecycle.startProgram([gate] { gate.wait(); }, [&] { ++stopRequests; });
    lifecycle.enterView(SimulationMode::TRAJECTORY_PREDICTION);

    EXPECT_TRUE(lifecycle.switchControlMode());
    EXPECT_EQ(stopRequests, 1);
    update();
    EXPECT_EQ(lifecycle.mode(), SimulationMode::STOPPING);
    EXPECT_EQ(completions, 0);

    release.set_value();
    ASSERT_TRUE(collect(1));
    EXPECT_EQ(collectionsAtStop, 1);
    EXPECT_EQ(stopDestination, SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL);
    EXPECT_EQ(lifecycle.mode(), SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL);
}

TEST_F(SimulationLifecycleTests, CloseOverridesAControlModeChangeAndWaitsForTheWorker)
{
    std::promise<void> release;
    auto gate = release.get_future().share();
    lifecycle.startProgram([gate] { gate.wait(); }, [&] { ++stopRequests; });

    EXPECT_TRUE(lifecycle.switchControlMode());
    lifecycle.close();
    EXPECT_EQ(stopRequests, 1);
    update();
    EXPECT_EQ(lifecycle.mode(), SimulationMode::STOPPING);
    EXPECT_EQ(completions, 0);

    release.set_value();
    ASSERT_TRUE(collect(1));
    EXPECT_EQ(collectionsAtStop, 1);
    EXPECT_EQ(stopDestination, SimulationMode::FINISHED);
    EXPECT_EQ(lifecycle.mode(), SimulationMode::FINISHED);
    EXPECT_FALSE(lifecycle.stop());
    update();
    EXPECT_EQ(completions, 1);
}

TEST_F(SimulationLifecycleTests, StopFromManualViewReturnsToManualControl)
{
    lifecycle.setMode(SimulationMode::MANUAL_CONTROL);
    lifecycle.enterView(SimulationMode::PRESENTATION_MODE);

    EXPECT_TRUE(lifecycle.stop());
    update();
    EXPECT_EQ(collections, 0);
    EXPECT_EQ(stopDestination, SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL);
    EXPECT_EQ(lifecycle.mode(), SimulationMode::WAITING_FOR_BEGIN_MANUAL_CONTROL);
}

TEST_F(SimulationLifecycleTests, ProgramFailureResetsAndAllowsARerun)
{
    lifecycle.startProgram([] { throw std::runtime_error("flight program failed"); }, [] {});
    ASSERT_TRUE(collect(1));

    ASSERT_TRUE(programError);
    EXPECT_THROW(std::rethrow_exception(programError), std::runtime_error);
    EXPECT_EQ(collectionsAtStop, 1);
    EXPECT_EQ(stopDestination, SimulationMode::WAITING_FOR_BEGIN);
    ASSERT_TRUE(lifecycle.canStartProgram());

    lifecycle.startProgram([] {}, [] {});
    ASSERT_TRUE(collect(2));
    EXPECT_FALSE(programError);
    EXPECT_EQ(completions, 1);
    EXPECT_EQ(lifecycle.mode(), SimulationMode::STANDARD_SIMULATION);
}
} // namespace
