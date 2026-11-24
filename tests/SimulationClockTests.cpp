#include <gtest/gtest.h>

#include "../src/simulation/SimulationClock.h"

using ofsim_simulation::SimulationClock;

TEST(SimulationClockTests, TimeFactorScalesElapsedTimeAndPhysicsBudget)
{
    SimulationClock clock;
    clock.reset(1000);

    EXPECT_EQ(clock.advance(1012, 1), 12u);
    EXPECT_EQ(clock.advance(1024, 4), 48u);
    EXPECT_EQ(clock.elapsed(), 60u);
}

TEST(SimulationClockTests, PauseAndStopDoNotAddTimeOnResume)
{
    SimulationClock clock;
    clock.reset(1000);
    clock.advance(1012, 1);

    EXPECT_EQ(clock.advance(2000, 0), 0u);
    EXPECT_EQ(clock.elapsed(), 12u);
    EXPECT_EQ(clock.advance(2012, 1), 12u);

    EXPECT_EQ(clock.advance(4000, -1), 0u);
    EXPECT_EQ(clock.elapsed(), 24u);
    EXPECT_EQ(clock.advance(4012, 1), 12u);
    EXPECT_EQ(clock.elapsed(), 36u);
}

TEST(SimulationClockTests, ResetClearsElapsedTimeAndStartsFromTheNewTimestamp)
{
    SimulationClock clock;
    clock.reset(1000);
    clock.advance(1100, 16);

    clock.reset(5000);
    EXPECT_EQ(clock.elapsed(), 0u);
    EXPECT_EQ(clock.advance(5012, 1), 12u);
    EXPECT_EQ(clock.elapsed(), 12u);
}
