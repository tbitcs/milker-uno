// sense_probe - Channel B drive proof readable over serial, no ears needed.
//
// Same bare digital drive as channel_b_probe (D13 HIGH, D8 LOW, D11
// toggling 5 s on / 5 s off), plus a 1 Hz print of the motor shield's
// Channel B current-sense pin (A1). If the output stage really delivers
// current to the coils, A1 shows it; if D11 is being driven but nothing
// reaches the load, A1 stays at the floor. Comparing this sketch's A1
// readings against the full firmware's (with the same readout added)
// isolates whether the BLE stack / full firmware environment kills the
// B output.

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
  for (int i = 0; i < 5; i++) {
    Serial.print("  A1=");
    Serial.println(analogRead(A1));
    delay(1000);
  }
  digitalWrite(11, LOW);
  Serial.println("B OFF");
  for (int i = 0; i < 5; i++) {
    Serial.print("  A1=");
    Serial.println(analogRead(A1));
    delay(1000);
  }
}
