#include "pro_data.h"

#include <cmath>

namespace meters {
namespace gamemem {

namespace {

bool Finite(float v) {
    return !std::isnan(v) && !std::isinf(v) && std::fabs(v) < 1.0e9f;
}

float Norm(const float* v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

float Dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

}  // namespace

ProLayout ProLayoutFor(int32_t shift) {
    ProLayout l;
    l.chargeType += shift;
    l.maxBoost += shift;
    l.boostLive += shift;
    l.secondTurbo += shift;
    l.power += shift;
    l.torque += shift;
    l.maxTorque += shift;
    l.maxPower += shift;
    l.maxMotorPower += shift;
    l.maxMotor2Power += shift;
    l.motorPower += shift;
    l.motorTorque += shift;
    l.wheelBase += shift;
    // The acceleration vector (0x4B0) and the axes (0xD9A0...) are not moved: the update of 2026-12-02 shifted everything from the engine on by 0x4050 and
    // left the state's head alone (found by reading GetLateralG in the new executable, and confirmed on a capture of that build).
    l.gDivisor += shift;
    l.gFlag += shift;
    return l;
}

bool ApplyLateralG(ProLayout* layout, const LateralGField& lateral, int32_t stateDisp) {
    if (!lateral.ok || lateral.coreDisp != stateDisp) return false;
    layout->accel = lateral.accel;
    layout->axisRight = lateral.axis;
    layout->axisUp = lateral.axis + 0x10;
    layout->axisForward = lateral.axis + 0x20;
    layout->gDivisor = lateral.divisor;
    layout->gFlag = lateral.flag;
    return true;
}

bool ProAnchorsMatch(const ProLayout& layout, int32_t chargeTypeDisp, int32_t maxBoostDisp, int32_t powerDisp, int32_t torqueDisp) {
    return chargeTypeDisp == layout.chargeType && maxBoostDisp == layout.maxBoost && powerDisp == layout.power && torqueDisp == layout.torque;
}

bool ReadProData(StateReadFn read, void* context, const ProLayout& layout, ProData* out) {
    ProData d;
    bool any = false;

    // The turbo: a car has one when the game's own charge type is not 0; its boost is the slowest stage of the chain, from 0 to the maximum.
    {
        int32_t type = 0;
        float maxBoost = 0.0f, live = 0.0f;
        if (read(context, layout.chargeType, &type, 4) && read(context, layout.maxBoost, &maxBoost, 4) && read(context, layout.boostLive, &live, 4) &&
            type >= 0 && type < 16 && Finite(maxBoost) && maxBoost >= 0.0f && maxBoost <= 10.0f && Finite(live) && live > -0.5f && live < 12.0f) {
            d.hasCharge = true;
            d.chargeType = type;
            d.maxBoost = maxBoost;
            d.boostLive = live < 0.0f ? 0.0f : live;
            any = true;
        }
        // The second turbo's multiplier (only the A80 has shown one): read on its own, so a car without it simply reads 1.
        float factor = 1.0f;
        if (d.hasCharge && read(context, layout.secondTurbo, &factor, 4) && Finite(factor) && factor >= 0.5f && factor <= 5.0f) {
            d.hasSecondTurbo = true;
            d.secondTurboFactor = factor;
        }
    }

    // The engine's live power and torque.
    {
        float power = 0.0f, torque = 0.0f, maxTorque = 0.0f;
        if (read(context, layout.power, &power, 4) && read(context, layout.torque, &torque, 4) && read(context, layout.maxTorque, &maxTorque, 4) &&
            Finite(power) && Finite(torque) && Finite(maxTorque) && power > -1.0e7f && power < 1.0e7f && torque > -1.0e5f && torque < 1.0e5f) {
            d.hasPower = true;
            d.powerW = power;
            d.torqueNm = torque;
            d.maxTorqueNm = maxTorque;
            any = true;
            // An electric car's engine reads 0 watts (and a constant 10 Nm); its motor's numbers are next to the electric speed. Both are read when sensible.
            // The car's claimed maximum power: the engine's, the motor's and a second motor's, as the game's own GetEngineHorsepower adds them.
            float maxParts[3] = {};
            const int32_t maxOffsets[3] = {layout.maxPower, layout.maxMotorPower, layout.maxMotor2Power};
            float maxTotal = 0.0f;
            for (int i = 0; i < 3; ++i) {
                if (read(context, maxOffsets[i], &maxParts[i], 4) && Finite(maxParts[i]) && maxParts[i] > 1.0f && maxParts[i] < 1.0e7f) maxTotal += maxParts[i];
            }
            d.maxPowerW = maxTotal;
            float motorPower = 0.0f, motorTorque = 0.0f;
            if (read(context, layout.motorPower, &motorPower, 4) && read(context, layout.motorTorque, &motorTorque, 4) && Finite(motorPower) && Finite(motorTorque) &&
                motorPower > 1.0f && motorPower < 1.0e7f && motorTorque > -1.0e5f && motorTorque < 1.0e5f) {
                d.powerW = power + motorPower;
                d.torqueNm = motorTorque;
            }
        }
    }

    // The tyres: three temperatures each, in kelvin, in four wheel structures a fixed distance apart. A tyre whose numbers are not between about -40 and
    // 180 degrees Celsius, or any unreadable one, leaves all four out.
    {
        bool ok = true;
        float celsius[4] = {};
        for (int w = 0; w < 4 && ok; ++w) {
            float kelvin[3] = {};
            if (!read(context, layout.wheelBase + w * layout.wheelStride, kelvin, sizeof(kelvin))) {
                ok = false;
                break;
            }
            float sum = 0.0f;
            for (float k : kelvin) {
                if (!Finite(k) || k < 233.0f || k > 453.0f) ok = false;
                sum += k;
            }
            celsius[w] = sum / 3.0f - 273.15f;
        }
        if (ok) {
            d.hasTyres = true;
            for (int w = 0; w < 4; ++w) d.tyreC[w] = celsius[w];
            any = true;
        }
    }

    // G-force: the car's acceleration vector against its own axes, over 9.81, as the game's GetLateralG does it (which returns 0 when its flag is set).
    {
        float accel[3] = {}, right[3] = {}, up[3] = {}, forward[3] = {}, divisor = 0.0f;
        uint8_t flag = 1;
        if (read(context, layout.accel, accel, 12) && read(context, layout.axisRight, right, 12) && read(context, layout.axisUp, up, 12) &&
            read(context, layout.axisForward, forward, 12) && read(context, layout.gDivisor, &divisor, 4) && read(context, layout.gFlag, &flag, 1) &&
            flag == 0 && Finite(divisor) && divisor > 5.0f && divisor < 20.0f && Finite(accel[0]) && Finite(accel[1]) && Finite(accel[2])) {
            const float nr = Norm(right), nu = Norm(up), nf = Norm(forward);
            if (nr > 0.9f && nr < 1.1f && nu > 0.9f && nu < 1.1f && nf > 0.9f && nf < 1.1f) {
                d.hasG = true;
                d.gLateral = Dot(accel, right) / divisor;
                d.gVertical = Dot(accel, up) / divisor;
                d.gForward = Dot(accel, forward) / divisor;
                any = true;
            }
        }
    }

    *out = d;
    return any;
}

}  // namespace gamemem
}  // namespace meters
