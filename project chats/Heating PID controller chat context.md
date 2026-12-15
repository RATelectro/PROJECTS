# Heating PID Controller — Chat Context Export

Exported: 2026-12-08

## Conversation transcript

### User — initial request, later corrected

For a 2-story 8x8m house, when the heating system is able to heat it up at 0.75deg/hr and cools down at 0.36deg/hr, what would be the reasonable pid coefficients values for the heat controller (with 0-100% control signal)? There is also a slower heater 1.16deg/hr and a faster cooling (0.42deg/hr), so show me coefficients range and decide on one universal variant. Enhance this prompt, then execute it.

### User — correction, subsequently clarified

For a 2-story 8x8m house, when the heating system is able to heat it up at 0.75deg/hr and cools down at 0.36deg/hr, what would be the reasonable pid coefficients values for the heat controller (with 0-100% control signal)? There is also a slower heater 0.16deg/hr and a faster cooling (0.42deg/hr), so show me coefficients range and decide on one universal variant. Enhance this prompt, then execute it.

### User — clarified request

For a 2-story 8x8m house, when the heating system is able to heat it up at 0.75deg/hr and cools down at 0.36deg/hr, what would be the reasonable pid coefficients values for the heat controller (with 0-100% control signal)? There is also a slower heater 0.16deg/hr and a faster cooling (0.42deg/hr), so show me coefficients range and decide on one universal variant. The heating speed is measured against the cooling (so 0.16deg/hr heating is measured with cooling environment, so the heaters are always able to heat up the house). Enhance this prompt, then execute it.

### Assistant

#### Enhanced prompt

Design a practical PID controller for a two-storey, 8 × 8 m house heated by a single 0–100% output. The following rates were measured under the same representative environmental conditions and are net rates:

- Heater 1: full-output warm-up 0.75°C/h; passive cooling 0.36°C/h.
- Heater 2: full-output warm-up 0.16°C/h; passive cooling 0.42°C/h.

The house has approximately first-order thermal behavior, no active cooling, and negligible measurement or actuator delay. Use a positional PID acting on room temperature error, with the controller output clamped to 0–100%. Give a reasonable coefficient range for both heater cases, select one robust universal tuning, and specify the time units, feedforward/initial integral value, integral anti-windup, sample interval, and derivative treatment. State all assumptions.

#### Executed solution

Assumptions:

- Set point around 21°C and outdoor temperature around 0°C during measurement.
- Therefore the measured indoor–outdoor difference was approximately 21°C.
- Heating power is approximately linear between 0% and 100%.
- Cooling loss is proportional to the indoor–outdoor temperature difference.
- No significant sensor lag, boiler delay, floor-heating delay, solar gain, or internal heat gain is included.

The floor dimensions do not affect the calculation once the measured heating and cooling rates are known.

A first-order thermal model is:

\[
\frac{dT}{dt}=\beta u-c
\]

where \(T\) is indoor temperature, \(u\) is heater output in percent, \(c\) is the passive cooling rate at the measurement condition, and \(\beta\) is the heating contribution per percent output.

At 100% output:

\[
100\beta-c=h
\]

so:

\[
\beta=\frac{h+c}{100}
\]

The estimated thermal time constant is:

\[
\tau \approx \frac{21}{c}
\]

Resulting process characteristics:

| Heater | Net heat rate at 100% | Cooling rate | Estimated time constant | Approx. gain |
|---|---:|---:|---:|---:|
| Heater 1 | 0.75°C/h | 0.36°C/h | 58 h | 0.65°C per 1% output |
| Heater 2 | 0.16°C/h | 0.42°C/h | 50 h | 0.29°C per 1% output |

The steady output needed to maintain the measured 21°C difference is:

\[
u_{\mathrm{FF}}=100\frac{c}{h+c}
\]

That gives approximately 32% for Heater 1 and 72% for Heater 2. The same PID coefficients can be used for both, but the feedforward or initial integral value should differ because the equilibrium outputs are very different.

Controller form:

\[
u=\operatorname{clip}\left(u_{\mathrm{FF}}+K_p e+K_i\int e\,dt+K_d\frac{de}{dt},\,0,\,100\right)
\]

where \(e=T_{\mathrm{setpoint}}-T_{\mathrm{room}}\), \(K_p\) is in %/°C, \(K_i\) is in %/(°C·h), and \(K_d\) is in %·h/°C.

For a 2–4 h desired closed-loop response, the approximate ranges are:

| Heater | \(K_p\) | \(K_i\) | Recommended \(K_d\) |
|---|---:|---:|---:|
| Heater 1 | 23–45 %/°C | 0.39–0.77 %/(°C·h) | 0 |
| Heater 2 | 43–86 %/°C | 0.86–1.72 %/(°C·h) | 0 |

Practical combined range:

\[
K_p=25\ldots85\ \%/\!^\circ\mathrm C
\]

\[
K_i=0.4\ldots1.7\ \%/(^\circ\mathrm C\cdot\mathrm h)
\]

\[
K_d=0
\]

Derivative action is unnecessary for this slow, nearly first-order process and would mostly amplify temperature-sensor noise.

Initial recommended universal variant:

\[
\boxed{K_p=60\ \%/\!^\circ\mathrm C,\quad K_i=1.0\ \%/(^\circ\mathrm C\cdot\mathrm h),\quad K_d=0}
\]

For the alternative controller form

\[
u=K_p\left(e+\frac{1}{T_i}\int e\,dt+T_d\frac{de}{dt}\right),
\]

this corresponds to \(K_p=60\), \(T_i=60\) h, and \(T_d=0\). The proportional band is approximately 1.7°C.

Initialization:

- Heater 1: `u_FF = 32%`; if no separate feedforward exists, initialize `I₀ = 32%`.
- Heater 2: `u_FF = 72%`; if no separate feedforward exists, initialize `I₀ = 72%`.

The integral must have anti-windup. A simple implementation stops integrating while the calculated output is saturated unless the temperature error is driving the output back out of saturation.

A 1-minute control interval is sufficient. If the controller expects hourly coefficients converted to minutes, \(K_i=1.0/60\approx0.0167\ \%/(^\circ\mathrm C\cdot\min)\). If it expects seconds, \(K_i=1.0/3600\approx0.000278\ \%/(^\circ\mathrm C\cdot s)\). \(K_p\) remains unchanged.

Under the stated model, a 2°C cold-start error was estimated to settle within approximately 0.05°C after about 5 h with Heater 1 and about 14 h with Heater 2. The slower case is mainly limited by physics: at 0.16°C/h, a 2°C rise requires at least 12.5 h even at 100% output. Overshoot was expected to remain around a few hundredths of a degree with anti-windup.

These are commissioning values rather than uniquely optimal coefficients. Real dead time, radiator or floor-heating delay, solar gain, occupancy, and uneven upstairs/downstairs temperatures may require field adjustment.

### User

if the control interval is 10 minues, what does it change?

### Assistant

With a 10-minute control interval, the physical tuning does not need to change. Only the discrete integral calculation changes.

Keep:

\[
K_p=60\ \%/\!^\circ\mathrm C,\qquad K_i=1.0\ \%/(^\circ\mathrm C\cdot\mathrm h),\qquad K_d=0
\]

For discrete control:

\[
\Delta t=\frac{10}{60}=0.1667\ \mathrm h
\]

\[
I_k=I_{k-1}+K_i e_k\Delta t
\]

Therefore:

\[
K_i\Delta t=1.0\times0.1667=0.1667
\]

If the controller defines `Ki` as the increment actually added each control cycle, use \(K_{i,\text{cycle}}=0.1667\ \%/\!^\circ\mathrm C\). A persistent 1°C error increases the integral output by about 0.167% every 10 minutes, or 1% per hour.

```c
dt_h = 10.0 / 60.0;
error = setpoint - temperature;

if (!saturated || error_reduces_saturation) {
    integral += 1.0 * error * dt_h;
}

output = feedforward + 60.0 * error + integral;
output = constrain(output, 0.0, 100.0);
```

If the controller internally accepts coefficients per minute, use \(K_i=1.0/60=0.0167\ \%/(^\circ\mathrm C\cdot\min)\).

Ten minutes is much faster than the house’s roughly 50–58 h thermal time constant, so the control interval does not materially degrade performance. If the API represents output as 0–1 instead of 0–100%, divide the percentage-based coefficients by 100.

### User

why Kp hac a dimension /c and Ki /(c*h)

### Assistant

Because the controller output is a percentage, each PID term must convert its input into `%`. Let \(e=T_{\text{setpoint}}-T_{\text{room}}\), whose unit is °C.

For the proportional term \(u_P=K_p e\), the input is current error in °C, so \(K_p\) must have units \(\%/\!^\circ\mathrm C\). With \(K_p=60\ \%/\!^\circ\mathrm C\), an error of 1°C produces a 60% proportional contribution and an error of 0.5°C produces 30%. No hour appears because proportional action responds only to present error.

For the integral term \(u_I=K_i\int e\,dt\), the integral has units \(^\circ\mathrm C\cdot\mathrm h\). Therefore \(K_i\) must have units \(\%/(^\circ\mathrm C\cdot\mathrm h)\). With \(K_i=1.0\), an error of 1°C maintained for 1 h adds 1% to output; maintained for 10 min, it adds 0.167%.

For the derivative term \(u_D=K_d\,de/dt\), the derivative has units \(^\circ\mathrm C/\mathrm h\), so \(K_d\) has units \(\%\cdot\mathrm h/\!^\circ\mathrm C\).

| Term | Input unit | Coefficient unit |
|---|---|---|
| P | \(^\circ\mathrm C\) | \(\%/\!^\circ\mathrm C\) |
| I | \(^\circ\mathrm C\cdot\mathrm h\) | \(\%/(^\circ\mathrm C\cdot\mathrm h)\) |
| D | \(^\circ\mathrm C/\mathrm h\) | \(\%\cdot\mathrm h/\!^\circ\mathrm C\) |

Here `%` means percentage points of the 0–100% heater signal. If the implementation uses a 0–1 output, divide all three coefficient values by 100.

### User

check if these calculations are right. Recalculate taking into consideration the time of year (in winter the indoor/outdoor difference can be up to 45 degrees (at nights), autumn-spring difference is around 20 degrees, and summer is around 10 degrees (at nights)). calculate both the universal coefficients and two optimized variants: cold winter variant (up to 45~50 degrees difference) and mild temperature difference variant 30~10 degrees difference (if there is a point in having two variants). The PID's output controls the mixing valve of a water heating system, and the idea is not to move this valve too much (like, not oscillating back and forth not to waste the valve's resource)

### Assistant

The earlier calculations were mostly consistent under the stated assumptions, but the universal \(K_p=60,\ K_i=1.0\) tuning is more aggressive than desirable for a motorized mixing valve. A 0.1°C temperature-error fluctuation would produce a 6% valve-command change.

Seasonal temperature difference mainly changes required valve position and heating reserve. It does not require proportionally scaling PID gains.

Keeping the assumption that measured rates correspond to a reference indoor–outdoor difference of approximately 21°C, the feedforward valve position needed to hold the house at steady state is:

\[
u_{\mathrm{FF}}(\Delta T)=100\frac{c}{h+c}\frac{\Delta T}{21}
\]

If the rates were measured at another reference difference, replace 21 with the actual \(\Delta T_{\mathrm{ref}}\).

| Indoor–outdoor difference | 0.75°C/h heater: holding output | 0.16°C/h heater: holding output |
|---:|---:|---:|
| 10°C | 15.4% | 34.5% |
| 20°C | 30.9% | 69.0% |
| 30°C | 46.3% | 103.4% — impossible |
| 45°C | 69.5% | impossible |
| 50°C | 77.2% | impossible |

The 0.16°C/h heater can maintain a maximum theoretical temperature difference of:

\[
\Delta T_{\max}=21\frac{0.16+0.42}{0.42}=29^\circ\mathrm C
\]

At a 30°C difference it is already slightly unable to maintain indoor temperature. At 45–50°C, no PID coefficients can fix the capacity shortfall.

The 0.75°C/h heater remains feasible at 50°C. Its full-output net warm-up rate falls to approximately 0.339°C/h at a 45°C difference and 0.253°C/h at a 50°C difference, so cold-weather recovery is slow even with correct control.

Controller form:

\[
u_{\mathrm{desired}}=u_{\mathrm{FF}}+K_p e+I
\]

\[
I_k=I_{k-1}+K_i e_k\Delta t
\]

with \(K_d=0\), output clamped to 0–100%, and integration prevented from winding up during saturation or actuator limiting.

| Variant | \(K_p\), %/°C | \(K_i\), %/(°C·h) | Integral increment per 10-min cycle | \(K_d\) |
|---|---:|---:|---:|---:|
| **Universal, valve-friendly** | **35** | **0.60** | **0.100 %/°C** | **0** |
| Cold winter, 45–50°C difference | 25 | 0.40 | 0.0667 %/°C | 0 |
| Mild conditions, 10–30°C difference | 45 | 0.75 | 0.125 %/°C | 0 |

For the alternative PI parameterization

\[
u=K_p\left(e+\frac{1}{T_i}\int e\,dt\right),
\]

the equivalent integral times are approximately 58.3 h for universal, 62.5 h for winter, and 60 h for mild.

Universal implementation at 10-minute intervals:

```c
error = setpoint - filtered_temperature;

if (!saturated || error_reduces_saturation) {
    integral += 0.100 * error;  // output percent per 10-minute cycle
}

desired_valve = feedforward + 35.0 * error + integral;
desired_valve = constrain(desired_valve, 0.0, 100.0);
```

There is some benefit in seasonal variants, but feedforward and actuator management matter more than coefficient changes. The winter variant uses lower proportional gain because the valve already operates around 70–77%, leaving limited upward reserve. Large proportional corrections would frequently push the command against 100% and then require it to unwind. Recovery is slower, but valve movement is reduced. The mild variant has more output reserve and can use a higher gain for faster recovery, at the cost of more valve movement.

For the simplest reliable configuration, use universal \(35/0.60/0\) year-round and update only feedforward with outdoor temperature.

Recommendations for reducing mixing-valve wear:

1. Filter room-temperature measurement with a 20–30 min low-pass filter. For a 30 min filter and 10 min updates:

   ```c
   filtered_temperature += 0.25 *
       (measured_temperature - filtered_temperature);
   ```

2. Separate PID calculation from valve movement. Calculate desired position every 10 minutes, but move the physical valve only when \(|u_{\mathrm{desired}}-u_{\mathrm{applied}}|\ge0.5\%\). Start with a 0.5% movement deadband; reduce it to 0.2–0.25% if noticeable room-temperature limit cycling occurs.

3. Add a dwell time for small trims: allow large corrections when necessary, but require approximately 20–30 min between small trimming movements.

4. Ramp setpoint changes after night setback at roughly 0.25–0.5°C/h rather than applying an immediate 2–3°C step, avoiding a large proportional valve jump.

5. Base anti-windup on the applied valve position. If command deadband, dwell timer, or rate limiter prevents the valve from following the PID request, the integrator must not accumulate as though the request had been applied.

Final commissioning recommendation for valve life: **\(K_p=35\), \(K_i=0.60\), \(K_d=0\)**, outdoor-dependent feedforward, filtered temperature, and a 0.5% valve-command deadband. Seasonal variants are optional refinements.

## Current consolidated configuration

- House: two-storey, 8 × 8 m.
- Actuator: 0–100% mixing-valve command.
- Control interval: 10 minutes.
- Controller type: PI; derivative disabled.
- Preferred universal tuning: \(K_p=35\ \%/\!^\circ\mathrm C\), \(K_i=0.60\ \%/(^\circ\mathrm C\cdot\mathrm h)\), \(K_d=0\).
- Discrete integral increment: `integral += 0.100 * error` per 10-minute cycle, subject to anti-windup.
- Feedforward reference: approximately 21°C indoor–outdoor difference; scale with measured seasonal difference.
- Important capacity limit: the 0.16°C/h heater cannot maintain an indoor–outdoor difference above approximately 29°C under the model.
- Main implementation concern: avoid valve chatter through sensor filtering, output movement deadband, small-trim dwell time, setpoint ramping, and actuator-aware anti-windup.
