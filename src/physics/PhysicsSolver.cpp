#include <algorithm>
#include <limits>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/rotate_vector.hpp>
#include <glm/gtx/vector_angle.hpp>
#include "PhysicsSolver.h"

using namespace ofsim_math_and_physics;
using namespace ofsim_world;

// constants used by the engine in the calculations:

constexpr f32 UPPER_ATMOSPHERE_BOUNDARY{98.0f};
constexpr f32 DENSE_ATMOSPHERE_BOUNDARY{20.0f};

constexpr f64 INIT_THRUST_MAGNITUDE = 0.01;
constexpr f64 ROCKET_FUEL_CONSUMPTION = 0.002;
constexpr u32 MAX_PREDICTION_TIME = 8000;

constexpr f64 ATM_ALTITUDE_FACTOR = 0.001; // altitude factor for atmosphere gradient calculation
constexpr f64 ATM_TRESHOLD = 4.0;          // altitude above which atmosphere is much less dense
constexpr f64 MIN_ATM_DRAG_FORCE = 0.0001;
constexpr f64 MIN_DRAG_ALTITUDE_KM = 0.05;

// constats below are used to calculate atmosphere drag force:
constexpr f64 V_ATM_FACTOR = 1.1;
constexpr f64 ALT_ATM_FACTOR = 1.2;

// the class and the method descriptions are in the header file

PhysicsSolver::PhysicsSolver(RocketPhysicalProperties& _rocketProperties,
                             CelestialBodyType _celestialBodyType, f64 _celestialBodyRadius,
                             i32 _MS_PER_UPDATE)
    : rocketProperties(_rocketProperties), celestialBodyType(_celestialBodyType),
      celestialBodyRadius(_celestialBodyRadius), ms_per_update(_MS_PER_UPDATE), thrustMagnitude(0.0)
{
    reset();
}

void PhysicsSolver::establishInitialOrientation(dvec3 rocketInitialPosition, const f64 _theta,
                                                const f64 _phi)
{
    thrustDirection = normalize(rocketInitialPosition - SolarSystemConstants::earthPos);

    thrustVector = thrustDirection * thrustMagnitude;
    rocketProperties.rotation = dvec3(_theta, 0, _phi);
    lastPos = rocketProperties.position;
    deltaP = dvec3(0.0);
}

u64 PhysicsSolver::calculateForces(u64 timeInterval)
{
    altitude = celestialBodyType == planet ? calculateAltitude(rocketProperties.position) : 0.0;
    if (altitude >= 0.0)
    {
        while (timeInterval >= ms_per_update)
        {
            double mass = rocketProperties.mass;

            if (!thrustCutOff)
            {
                addForce(thrustVector);
            }

            if (mass < min_mass)
            {
                updateThrustMagnitude(min_thrust);
            }

            if (!thrustCutOff)
            {
                rocketProperties.mass = (mass -= ROCKET_FUEL_CONSUMPTION * thrustMagnitude);
            }

            updatePhysics(ms_per_update / 1000.0f);
            timeInterval -= ms_per_update;

            deltaP = rocketProperties.position - lastPos;
            lastPos = rocketProperties.position;

            calculateAtmosphereGradient();
            calculateAtmosphericDragForce();
        }
    }

    return timeInterval;
}

void PhysicsSolver::updatePhysics(f64 deltaTime)
{
    dvec3& velocity = rocketProperties.velocity;
    dvec3& position = rocketProperties.position;

    const dvec3 radialDirection = normalize(position - SolarSystemConstants::earthPos);
    const dvec3 gravityForceVector = radialDirection * SolarSystemConstants::GConst;

    dvec3 sumOfForces{0.0};

    for (unsigned int i = 0; i < forces.size(); i++)
    {
        sumOfForces += forces[i];
    }

    velocity += (gravityForceVector + (sumOfForces / rocketProperties.mass)) * deltaTime;
    position += velocity * deltaTime;

    if (celestialBodyType == planet)
    {
        altitude = calculateAltitude(position);
        if (altitude <= 0.0)
        {
            const dvec3 offset = position - SolarSystemConstants::earthPos;
            const dvec3 normal = offset == dvec3(0.0) ? radialDirection : normalize(offset);
            position = SolarSystemConstants::earthPos + normal * celestialBodyRadius;
            velocity = dvec3(0.0);
            altitude = 0.0;
        }
    }

    resetForces();
}

void PhysicsSolver::predictTrajectory(u64 elapsedTime)
{
    trajectoryPredictionX.clear();
    trajectoryPredictionY.clear();
    trajectoryPredictionZ.clear();

    constexpr u64 predictionLimitMs = MAX_PREDICTION_TIME * 1000ULL;
    if (elapsedTime >= predictionLimitMs || calculateAltitude(rocketProperties.position) < 0.0)
        return;

    dvec3 currentVelocity = rocketProperties.velocity;
    dvec3 position = rocketProperties.position;

    const f64 remainingSeconds = (predictionLimitMs - elapsedTime) / 1000.0;
    const f64 deltaTime = remainingSeconds / prediction_steps;

    for (u32 index = 0; index < prediction_steps; index++)
    {
        dvec3 gravityForceVector =
            normalize(position - SolarSystemConstants::earthPos) * SolarSystemConstants::GConst;

        currentVelocity += gravityForceVector * deltaTime;
        position += currentVelocity * deltaTime;

        if (calculateAltitude(position) < 0.0)
        {
            break;
        }

        trajectoryPredictionX.push_back(position.x);
        trajectoryPredictionY.push_back(position.y);
        trajectoryPredictionZ.push_back(position.z);
    }
}

void PhysicsSolver::reset()
{
    resetForces();
    trajectoryPredictionX.clear();
    trajectoryPredictionY.clear();
    trajectoryPredictionZ.clear();

    thrustMagnitude = min_thrust;
    thrustCutOff = true;
    rocketProperties.thrustMagnitude = thrustMagnitude;
    thrustVector = thrustDirection * thrustMagnitude;
    lastPos = rocketProperties.position;
    deltaP = dvec3(0.0);

    altitude = celestialBodyType == planet ? calculateAltitude(rocketProperties.position) : 0.0;
    calculateAtmosphereGradient();
    calculateAtmosphericDragForce();
}

void PhysicsSolver::updateThrustMagnitude(f64 newMagintude)
{
    thrustMagnitude = newMagintude;
    thrustVector = thrustDirection * thrustMagnitude;
    thrustCutOff = false;

    rocketProperties.thrustMagnitude = newMagintude;

    if (newMagintude <= INIT_THRUST_MAGNITUDE)
    {
        thrustCutOff = true;
    }
}

void PhysicsSolver::rotateRocketAndThrust(dvec3 deltaRotation)
{
    if (deltaRotation.x != 0)
    {
        thrustDirection = glm::rotateX(thrustDirection, glm::radians(deltaRotation.x));
    }

    if (deltaRotation.y != 0)
    {
        thrustDirection = glm::rotateY(thrustDirection, glm::radians(deltaRotation.y));
    }

    if (deltaRotation.z != 0)
    {
        thrustDirection = glm::rotateZ(thrustDirection, glm::radians(deltaRotation.z));
    }

    thrustDirection = normalize(thrustDirection);
    thrustVector = thrustDirection * thrustMagnitude;

    // rotate rocket orientation:
    rocketProperties.rotation += deltaRotation;
}

void PhysicsSolver::calculateAtmosphereGradient()
{
    f32 factor = altitude > ATM_TRESHOLD ? ATM_ALTITUDE_FACTOR * altitude * altitude : 0.0;

    b = ob - factor;
    b = b < 0 ? 0 : b;

    r = orr - factor;
    r = r < 0 ? 0 : r;

    g = og - factor;
    g = g < 0 ? 0 : g;
}

void PhysicsSolver::calculateAtmosphericDragForce()
{
    atmosphereDragForceMagnitude = 0.0;
    if (length(rocketProperties.velocity) > 0.0)
    {
        dvec3 forceDirection = normalize(rocketProperties.velocity) * -1.0;
        f64 velocityMagnitude = V_ATM_FACTOR * length(rocketProperties.velocity);
        f64 altitudeMagnitude = 1.0 / (std::max(altitude, MIN_DRAG_ALTITUDE_KM) * ALT_ATM_FACTOR);
        if (altitude > DENSE_ATMOSPHERE_BOUNDARY)
        {
            altitudeMagnitude *= 1.0 / altitude;
        }

        dvec3 dragForce = forceDirection * velocityMagnitude * altitudeMagnitude;

        if (length(dragForce) > MIN_ATM_DRAG_FORCE && altitude < UPPER_ATMOSPHERE_BOUNDARY)
        {
            addForce(dragForce);
        }

        atmosphereDragForceMagnitude = length(dragForce);
    }
}

double PhysicsSolver::calculateAltitude(const dvec3& position) const
{
    const auto height = length(position - SolarSystemConstants::earthPos) - celestialBodyRadius;
    const auto surfaceTolerance = 2.0 * std::numeric_limits<f64>::epsilon() * celestialBodyRadius;
    return std::abs(height) <= surfaceTolerance ? 0.0 : height;
}
