# Sensor Tuning Instruction

### Step-by-Step Calibration Procedure (Clarity vs. LED Lifespan)
1. Flash & Open Serial Monitor (115200 baud):
	• Keep the trackball seated in its housing so the lens-to-ball distance (~2.4 mm target) matches real use.
	• Both sensors boot at the datasheet default Step 14 (16.8 mA) in Always-On Run Mode.
2. Sweep Downward First (Lifespan Check):
	• Send 14, then step down (12, 10, 8, 6) while slowly rolling and twisting the ball across different spots (including any patterns, seams, or gloss variations).
	• Note the lowest step where IQ stays ≥ 70–80 and Frame_Avg stays ≥ 70 without sudden IQ dips.
3. Sweep Upward for High-Speed Margin (Clarity Check):
	• Step upward (12, 14, 16, 18, 20) and perform fast flicks on the ball.
	• Watch Shutter (µs) and DXOVF / DYOVF: higher LED current shortens exposure time (Shutter), preventing motion blur on fast flicks.
	• Stop increasing once Shutter drops below ~35–45 µs and Frame_Avg sits cleanly around 90–160 (well below 255 saturation). Avoid running above Step 18–20 (21.6–24 mA) unless necessary, as lower current plus Sleep3 extends IR LED lifespan substantially.
4. Balance Sensor A vs. Sensor B Individually:
	• Compare Sensor A and Sensor B side by side at your candidate step. If one sensor has a slightly larger air gap (lower Frame_Avg / higher Shutter), bump only that sensor with a<step> or b<step> until both sensors report similar Frame_Avg and Shutter numbers.
5. Verify Sleep3 Mode (s command):
	• Send s to enable Sleep1 + Sleep2 + Sleep3 (0x06 = 0x30), let the ball sit untouched for 25+ seconds (so it enters Sleep3 at 20.48 s), then gently nudge the ball to verify instant wake-up with zero missed motion.
Once you run the sweep, reply with your Serial Monitor readings across a few steps (e.g., Steps 8, 12, 14, 16, 18 showing FrameAvg, IQ, and Shutter for Sensor A and Sensor B, plus your ball color/material), and I'll help you pick the optimal per-sensor current values.

### Personal Result: Sensor A (90° East) step 14; Sensor B (90° West) step 15.
