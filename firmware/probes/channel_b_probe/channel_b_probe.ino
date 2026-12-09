// channel_b_probe - minimal Channel B isolation test for the stroker build.
//
// Purpose: remove the entire stroker firmware from the equation. This
// sketch does exactly three things, with plain digital writes (no PWM
// timer, no BLE, no interlocks):
//
//   D13 HIGH  (Channel B direction, constant)
//   D8  LOW   (Channel B brake, released)
//   D11 toggles HIGH 5 s / LOW 5 s (Channel B output)
//
// If the solenoid coils click every 5 seconds under this sketch, the
// shield, wiring, and coils are good and the fault lives in the main
// firmware. If they stay silent, no firmware can fix it and the fault
// is in the shield's B stage or the coil wiring.
//
// Channel A is held fully off (D3 LOW, D9 LOW, D12 HIGH). The fan relay
// pin D7 is held LOW (relay released, fan in its default state).

void setup() {
  digitalWrite(3, LOW);
  pinMode(3, OUTPUT);
  digitalWrite(12, HIGH);
  pinMode(12, OUTPUT);
  digitalWrite(9, LOW);
  pinMode(9, OUTPUT);

  digitalWrite(7, LOW);
  pinMode(7, OUTPUT);

  digitalWrite(13, HIGH);
  pinMode(13, OUTPUT);
  digitalWrite(8, LOW);
  pinMode(8, OUTPUT);
  digitalWrite(11, LOW);
  pinMode(11, OUTPUT);

  Serial.begin(115200);
}

void loop() {
  digitalWrite(11, HIGH);
  Serial.println("B ON");
  delay(5000);
  digitalWrite(11, LOW);
  Serial.println("B OFF");
  delay(5000);
}
