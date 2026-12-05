// The pro skin's numbers: boost, tyre temperatures, G-force and engine power (src\meters\gamemem\pro_data.h), and how they travel in a Reading.
#include "meterstest.h"

#include "meters/gamemem/car_source.h"
#include "meters/gamemem/pro_data.h"
#include "meters/telemetry.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace mtr {

namespace {

using meters::gamemem::ProData;
using meters::gamemem::ProLayout;

// A made-up car state block with the numbers placed where the studied game build has them (or moved by `shift`).
struct State {
    std::vector<uint8_t> bytes;
    ProLayout layout;
    explicit State(int32_t shift = 0) : bytes(0x48000 + 0x1000, 0), layout(meters::gamemem::ProLayoutFor(shift)) {}
    template <class T>
    void Put(int32_t offset, T value) { std::memcpy(&bytes[static_cast<size_t>(offset)], &value, sizeof(T)); }
    void PutVec(int32_t offset, float x, float y, float z) { Put<float>(offset, x); Put<float>(offset + 4, y); Put<float>(offset + 8, z); }

    // A turbo car at full boost with warm tyres, cornering to the right and accelerating.
    void Fill() {
        Put<int32_t>(layout.chargeType, 1);
        Put<float>(layout.maxBoost, 2.0f);
        Put<float>(layout.boostLive, 1.0f);
        Put<float>(layout.power, 450000.0f);
        Put<float>(layout.torque, 807.0f);
        Put<float>(layout.maxTorque, 529.0f);
        for (int w = 0; w < 4; ++w) {
            const float kelvin = 273.15f + 60.0f + 10.0f * static_cast<float>(w);
            for (int k = 0; k < 3; ++k) Put<float>(layout.wheelBase + w * layout.wheelStride + 4 * k, kelvin + 0.2f * static_cast<float>(k));
        }
        PutVec(layout.accel, 5.0f, 14.715f, 2.0f);        // m/s2
        PutVec(layout.axisRight, 0.0f, 1.0f, 0.0f);
        PutVec(layout.axisUp, 0.0f, 0.0f, 1.0f);
        PutVec(layout.axisForward, 1.0f, 0.0f, 0.0f);
        Put<float>(layout.gDivisor, 9.81f);
        Put<uint8_t>(layout.gFlag, 0);
    }
};

bool Read(void* context, int32_t offset, void* out, size_t size) {
    const State* s = static_cast<const State*>(context);
    if (offset < 0 || static_cast<size_t>(offset) + size > s->bytes.size()) return false;
    std::memcpy(out, &s->bytes[static_cast<size_t>(offset)], size);
    return true;
}

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

}  // namespace

void TestPro() {
    using meters::gamemem::ReadProData;

    // Everything present: a turbo car with warm tyres in a right-hand corner under acceleration.
    State state;
    state.Fill();
    ProData d;
    const bool any = ReadProData(&Read, &state, state.layout, &d);
    Check(any && d.hasCharge && d.chargeType == 1 && Near(d.maxBoost, 2.0f, 0.001f) && Near(d.boostLive, 1.0f, 0.001f),
          "pro: the turbo's charge type, maximum and live boost are read");
    Check(d.hasPower && Near(d.powerW, 450000.0f, 1.0f) && Near(d.torqueNm, 807.0f, 0.01f) && Near(d.maxTorqueNm, 529.0f, 0.01f),
          "pro: the engine's live power and torque are read");
    Check(d.hasTyres && Near(d.tyreC[0], 60.2f, 0.01f) && Near(d.tyreC[1], 70.2f, 0.01f) && Near(d.tyreC[2], 80.2f, 0.01f) && Near(d.tyreC[3], 90.2f, 0.01f),
          "pro: the four tyres are read in degrees Celsius (the mean of three kelvin readings each), rear left first", "%g %g %g %g", d.tyreC[0], d.tyreC[1], d.tyreC[2], d.tyreC[3]);
    Check(d.hasG && Near(d.gLateral, 1.5f, 0.001f) && Near(d.gForward, 5.0f / 9.81f, 0.001f) && Near(d.gVertical, 2.0f / 9.81f, 0.001f),
          "pro: G-force is the acceleration against the car's own axes over 9.81 (1.5 g to the right here)", "%g %g %g", d.gLateral, d.gForward, d.gVertical);

    // The second turbo: its multiplier is read with the boost; the reading carries it only once the model is known to have one.
    {
        using meters::gamemem::TwinTurboMemory;
        Check(!d.hasSecondTurbo && d.secondTurboFactor == 1.0f, "pro: a 0 at the second turbo's place is not a multiplier (left at 1)",
              "%d %g", d.hasSecondTurbo ? 1 : 0, d.secondTurboFactor);
        State twin;
        twin.Fill();
        twin.Put<float>(twin.layout.secondTurbo, 1.4f);
        ProData t;
        ReadProData(&Read, &twin, twin.layout, &t);
        Check(t.hasSecondTurbo && Near(t.secondTurboFactor, 1.4f, 0.001f), "pro: the second turbo's multiplier is read (1.4 while it is in)");
        twin.Put<float>(twin.layout.secondTurbo, 9.0f);
        ProData wild;
        ReadProData(&Read, &twin, twin.layout, &wild);
        Check(!wild.hasSecondTurbo && wild.hasCharge, "pro: a second turbo multiplier outside 0.5 to 5 is left out, and the boost is still read");
        State moved(0x4050);
        moved.Fill();
        moved.Put<float>(moved.layout.secondTurbo, 1.4f);
        ProData m;
        ReadProData(&Read, &moved, moved.layout, &m);
        Check(Near(m.secondTurboFactor, 1.4f, 0.001f) && moved.layout.secondTurbo == 0xF55C + 0x4050, "pro: the second turbo's place moves with the layout");

        meters::gamemem::CarSample s;
        s.pro = t;
        meters::Reading r = meters::gamemem::ReadingFromSample(s, 0, 1);
        Check(!(r.valid & meters::kHasBoost2) && (r.valid & meters::kHasBoost), "pro: a twin-turbo car not yet known as one shows a plain boost gauge");
        s.twinKnown = true;
        r = meters::gamemem::ReadingFromSample(s, 0, 1);
        Check((r.valid & meters::kHasBoost2) && r.boost2 == 1.0f, "pro: a known twin with its second turbo in reads boost2 = 1");
        s.pro.secondTurboFactor = 1.0f;
        r = meters::gamemem::ReadingFromSample(s, 0, 1);
        Check((r.valid & meters::kHasBoost2) && r.boost2 == 0.0f, "pro: a known twin with its second turbo out reads boost2 = 0, and stays a twin");
        s.pro.chargeType = 0;
        r = meters::gamemem::ReadingFromSample(s, 0, 1);
        Check(!(r.valid & (meters::kHasBoost | meters::kHasBoost2)), "pro: no second turbo without a turbo");

        meters::Channel channel;
        meters::Reading sent;
        sent.valid = meters::kHasBoost | meters::kHasBoost2;
        sent.boost = 0.8f;
        sent.boost2 = 1.0f;
        sent.maxPowerKw = 451.0f;
        channel.Publish(sent);
        meters::Reading got;
        Check(channel.Read(&got) && got.boost2 == 1.0f && got.boost == 0.8f && got.maxPowerKw == 451.0f, "pro: boost2 travels through the channel with the rest");

        TwinTurboMemory memory;
        memory.NewDrive("BP_13212_C");
        Check(!memory.Known() && !memory.See(true, 1.0f) && !memory.Known(), "pro: a model is not a twin while its multiplier stays at 1");
        Check(memory.See(true, 1.4f) && memory.Known() && !memory.See(true, 1.4f), "pro: the first time the second turbo comes in is told once, and the model is a twin from then on");
        memory.NewDrive("BP_11822_C");
        Check(!memory.Known() && !memory.See(false, 1.4f) && !memory.Known(), "pro: another model starts unknown, and an unread multiplier tells nothing");
        memory.NewDrive("BP_13212_C");
        Check(memory.Known(), "pro: the next drive with the twin's model shows both turbos from the start");
        memory.NewDrive("");
        Check(!memory.Known() && memory.See(true, 1.4f) && memory.Known(), "pro: a car of no known model is a twin for the drive its second turbo came in");
        memory.NewDrive("");
        Check(!memory.Known(), "pro: ... and not for the next drive, which may be another car");
        TwinTurboMemory full;
        char name[32];
        for (int i = 0; i < TwinTurboMemory::kModels + 2; ++i) {
            snprintf(name, sizeof(name), "BP_%d_C", 20000 + i);
            full.NewDrive(name);
            full.See(true, 1.4f);
        }
        full.NewDrive("BP_20000_C");
        const bool firstKept = full.Known();
        snprintf(name, sizeof(name), "BP_%d_C", 20000 + TwinTurboMemory::kModels + 1);
        full.NewDrive(name);
        Check(firstKept && !full.Known(), "pro: the memory keeps the first 16 models and forgets nothing it holds");
    }

    // A car with no turbo: type 0. The gauge's data is still read, and the reading leaves boost out.
    {
        // An electric car: the engine's power reads 0 and the motor's carries the number, above 1000 kW too.
        // The car's claimed maximum power: the engine's, the motor's and a second motor's added; a value that is not sane is left out.
        State claimed;
        claimed.Fill();
        claimed.Put<float>(claimed.layout.maxPower, 417592.0f);
        ProData c;
        ReadProData(&Read, &claimed, claimed.layout, &c);
        Check(Near(c.maxPowerW, 417592.0f, 1.0f), "pro: the car's maximum power is read (417.6 kW here)", "%g", c.maxPowerW);
        claimed.Put<float>(claimed.layout.maxMotorPower, 100000.0f);
        claimed.Put<float>(claimed.layout.maxMotor2Power, 3.0e7f);   // not sane: left out
        ReadProData(&Read, &claimed, claimed.layout, &c);
        Check(Near(c.maxPowerW, 517592.0f, 1.0f), "pro: the motor's maximum power is added and a second motor's absurd value is left out", "%g", c.maxPowerW);
        meters::gamemem::CarSample cs;
        cs.pro = c;
        Check(Near(meters::gamemem::ReadingFromSample(cs, 0, 1).maxPowerKw, 517.592f, 0.01f), "pro: the reading carries the maximum power in kilowatts");
        State electric;
        electric.Fill();
        electric.Put<float>(electric.layout.power, 0.0f);
        electric.Put<float>(electric.layout.torque, 10.0f);
        electric.Put<float>(electric.layout.motorPower, 1669134.0f);
        electric.Put<float>(electric.layout.motorTorque, 569.0f);
        ProData e;
        ReadProData(&Read, &electric, electric.layout, &e);
        Check(e.hasPower && Near(e.powerW, 1669134.0f, 1.0f) && Near(e.torqueNm, 569.0f, 0.01f),
              "pro: an electric car's power and torque are the motor's (1669 kW here), since the engine's read 0", "%g %g", e.powerW, e.torqueNm);
        meters::gamemem::CarSample es;
        es.pro = e;
        Check(Near(meters::gamemem::ReadingFromSample(es, 0, 1).powerKw, 1669.134f, 0.01f), "pro: the reading carries more than 999 kW");
        ProData combustion;
        ReadProData(&Read, &state, state.layout, &combustion);
        Check(Near(combustion.powerW, 450000.0f, 1.0f) && Near(combustion.torqueNm, 807.0f, 0.01f), "pro: a combustion car (motor power 0) keeps the engine's power and torque");
        State plain;
        plain.Fill();
        plain.Put<int32_t>(plain.layout.chargeType, 0);
        plain.Put<float>(plain.layout.maxBoost, 1.6f);   // the Ford GT: leftover settings
        plain.Put<float>(plain.layout.boostLive, 0.0f);
        ProData p;
        ReadProData(&Read, &plain, plain.layout, &p);
        meters::gamemem::CarSample s;
        s.pro = p;
        const meters::Reading r = meters::gamemem::ReadingFromSample(s, 0, 1);
        Check(p.hasCharge && p.chargeType == 0 && !(r.valid & meters::kHasBoost),
              "pro: a car whose charge type is 0 (the Ford GT with its leftover 1.6 bar) gets no boost, whatever its maximum says");
    }

    // Each group is left out on its own when its numbers are not sensible.
    {
        State bad;
        bad.Fill();
        bad.Put<float>(bad.layout.wheelBase + 2 * bad.layout.wheelStride, 100.0f);   // 100 K: not a tyre
        bad.Put<uint8_t>(bad.layout.gFlag, 1);                                       // the game's own G switch is off
        ProData p;
        ReadProData(&Read, &bad, bad.layout, &p);
        Check(!p.hasTyres && !p.hasG && p.hasCharge && p.hasPower, "pro: an implausible tyre temperature and the game's G flag leave out only their own groups");
        State skew;
        skew.Fill();
        skew.PutVec(skew.layout.axisRight, 0.0f, 5.0f, 0.0f);   // not a unit vector
        ProData q;
        ReadProData(&Read, &skew, skew.layout, &q);
        Check(!q.hasG && q.hasTyres, "pro: axes that are not unit vectors leave G-force out");
        State empty;   // all zeros: kelvin 0 is no tyre, the divisor 0 is no G
        ProData z;
        const bool anyZero = ReadProData(&Read, &empty, empty.layout, &z);
        Check(!z.hasTyres && !z.hasG && anyZero && z.hasCharge && z.chargeType == 0,
              "pro: an all-zero block reads as a car with no turbo, no tyres and no G-force", "%d", anyZero ? 1 : 0);
        ProData unreadable;
        const bool none = ReadProData([](void*, int32_t, void*, size_t) { return false; }, nullptr, state.layout, &unreadable);
        Check(!none && !unreadable.hasCharge && !unreadable.hasPower && !unreadable.hasTyres && !unreadable.hasG, "pro: nothing readable gives nothing");
    }

    // A game update that moves the whole block by the same distance is followed; the four getters decide whether the layout fits.
    {
        State moved(0x120);
        moved.Fill();
        ProData p;
        ReadProData(&Read, &moved, moved.layout, &p);
        Check(p.hasCharge && p.hasTyres && p.hasG && p.hasPower && Near(p.gLateral, 1.5f, 0.001f), "pro: the whole layout moved by 0x120 is read the same");
        // The update of 2026-12-02 moved the state from the engine on by 0x4050 bytes and left its head alone: the G-force's vectors stay, its divisor and flag move.
        const ProLayout afterUpdate = meters::gamemem::ProLayoutFor(0x4050);
        Check(afterUpdate.accel == 0x4B0 && afterUpdate.axisRight == 0xD9A0 && afterUpdate.gDivisor == 0x453D4 + 0x4050 && afterUpdate.gFlag == 0x453D0 + 0x4050 && afterUpdate.chargeType == 0xF2E0 + 0x4050,
              "pro: with the state afterUpdate by 0x4050 the acceleration and the axes stay put while the divisor, the flag and the engine's fields move");
        const ProLayout base = meters::gamemem::ProLayoutFor(0);
        Check(meters::gamemem::ProAnchorsMatch(base, 0xF2E0, 0xF2F8, 0xF5D4, 0xF5D8) && !meters::gamemem::ProAnchorsMatch(base, 0xF2E0, 0xF2F8, 0xF5D8, 0xF5D8) &&
                  meters::gamemem::ProAnchorsMatch(meters::gamemem::ProLayoutFor(0x120), 0xF400, 0xF418, 0xF6F4, 0xF6F8),
              "pro: the extras are trusted only when the game's four getters sit where the layout puts them, moved by the same distance");
        // The places the game's own GetLateralG reads win over the fallback, but only when it was decoded and reaches the engine speed's state block.
        meters::gamemem::LateralGField lateral;
        lateral.ok = true;
        lateral.coreDisp = 0x38;
        lateral.accel = 0x4C0;
        lateral.axis = 0xDA00;
        lateral.flag = 0x49420;
        lateral.divisor = 0x49424;
        ProLayout decoded = meters::gamemem::ProLayoutFor(0x4050);
        const bool applied = meters::gamemem::ApplyLateralG(&decoded, lateral, 0x38);
        Check(applied && decoded.accel == 0x4C0 && decoded.axisRight == 0xDA00 && decoded.axisUp == 0xDA10 && decoded.axisForward == 0xDA20 && decoded.gFlag == 0x49420 &&
                  decoded.gDivisor == 0x49424 && decoded.power == 0xF5D4 + 0x4050,
              "pro: a decoded GetLateralG puts the acceleration, the axes, the flag and the divisor where the game's code reads them, and nothing else");
        ProLayout otherBlock = meters::gamemem::ProLayoutFor(0x4050);
        const bool appliedOther = meters::gamemem::ApplyLateralG(&otherBlock, lateral, 0x40);
        lateral.ok = false;
        ProLayout notDecoded = meters::gamemem::ProLayoutFor(0x4050);
        const bool appliedNone = meters::gamemem::ApplyLateralG(&notDecoded, lateral, 0x38);
        Check(!appliedOther && !appliedNone && otherBlock.accel == 0x4B0 && otherBlock.gDivisor == 0x453D4 + 0x4050 && notDecoded.axisRight == 0xD9A0 &&
                  notDecoded.gFlag == 0x453D0 + 0x4050,
              "pro: GetLateralG not decoded, or reaching another state block, leaves the fallback places");
    }

    // The numbers become a Reading as the skin wants them, and survive the channel.
    {
        meters::gamemem::CarSample s;
        s.hasSpeed = true;
        s.speedKph = 100.0f;
        s.pro = d;
        const meters::Reading r = meters::gamemem::ReadingFromSample(s, 0, 5);
        Check((r.valid & meters::kHasBoost) && Near(r.boost, 0.5f, 0.001f) && Near(r.maxBoost, 2.0f, 0.001f) && (r.valid & meters::kHasTyres) && Near(r.tyreC[3], 90.2f, 0.01f) &&
                  (r.valid & meters::kHasG) && Near(r.gLateral, 1.5f, 0.001f) && (r.valid & meters::kHasPower) && Near(r.powerKw, 450.0f, 0.01f) &&
                  Near(r.torqueNm, 807.0f, 0.01f),
              "pro: the reading carries boost as a share of the maximum, the tyres, G-force and power in kilowatts");
        meters::Channel channel;
        channel.Publish(r);
        meters::Reading back;
        Check(channel.Read(&back) && Near(back.boost, r.boost, 1.0e-6f) && Near(back.maxBoost, r.maxBoost, 1.0e-6f) && Near(back.tyreC[0], r.tyreC[0], 1.0e-6f) && Near(back.tyreC[3], r.tyreC[3], 1.0e-6f) &&
                  Near(back.gLateral, r.gLateral, 1.0e-6f) && Near(back.gForward, r.gForward, 1.0e-6f) && Near(back.powerKw, r.powerKw, 1.0e-6f) &&
                  Near(back.torqueNm, r.torqueNm, 1.0e-6f) && back.valid == r.valid && back.tickMs == r.tickMs,
              "pro: the new numbers go through the lock-free channel unchanged");
        // The rally event: the push replaces the engine's number, its torque is the push over the engine's angular speed; the claimed maximum stays.
        meters::gamemem::CarSample rally = s;
        rally.hasRpm = true;
        rally.rpm = 6000.0f;
        rally.hasPush = true;
        rally.pushW = 150000.0f;
        const meters::Reading pushed = meters::gamemem::ReadingFromSample(rally, 0, 5);
        rally.rpm = 300.0f;
        const meters::Reading stalled = meters::gamemem::ReadingFromSample(rally, 0, 5);
        Check((pushed.valid & meters::kHasPower) && Near(pushed.powerKw, 150.0f, 0.01f) && Near(pushed.torqueNm, 150000.0f / (6000.0f * 0.10471976f), 0.05f) &&
                  Near(pushed.maxPowerKw, r.maxPowerKw, 0.001f) && Near(stalled.powerKw, 150.0f, 0.01f) && stalled.torqueNm == 0.0f,
              "pro: in the rally event the power is the push, its torque the push over the engine's angular speed (0 below 600 rpm), the claimed maximum unchanged",
              "power %.1f torque %.1f max %.1f stalled torque %.1f", static_cast<double>(pushed.powerKw), static_cast<double>(pushed.torqueNm),
              static_cast<double>(pushed.maxPowerKw), static_cast<double>(stalled.torqueNm));
        meters::gamemem::CarSample over;
        over.hasSpeed = true;
        over.speedKph = 10.0f;
        over.pro.hasCharge = true;
        over.pro.chargeType = 1;
        over.pro.maxBoost = 2.0f;
        over.pro.boostLive = 9.0f;
        Check(Near(meters::gamemem::ReadingFromSample(over, 0, 1).boost, 1.2f, 0.001f), "pro: a boost far past the maximum is capped at 120 percent");
    }
}

}  // namespace mtr
