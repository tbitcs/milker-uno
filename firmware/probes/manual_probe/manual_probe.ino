// manual_probe - Channel B under full manual control, nothing cycles.
//
// Same pin setup as the other probes (D13 HIGH direction, D8 LOW brake
// released, D11 the Channel B output, Channel A held off, D7 LOW), but
// the output changes ONLY when a serial command arrives:
//
//   1   B on     (D11 HIGH)
//   0   B off    (D11 LOW)
//   a   print the Channel B current-sense reading (A1) right now
//
// After every 1/0 the sketch waits 300 ms for the coil current to
// settle and prints the A1 reading with the state, so cause and effect
// sit on one line. No timers, no BLE, no automatic anything.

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
  Serial.println("manual probe ready - send 1 (B on), 0 (B off), a (read A1)");
}

void loop() {
  if (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '1') {
      digitalWrite(11, HIGH);
      delay(300);
      Serial.print("B ON  A1=");
      Serial.println(analogRead(A1));
    } else if (c == '0') {
      digitalWrite(11, LOW);
      delay(300);
      Serial.print("B OFF A1=");
      Serial.println(analogRead(A1));
    } else if (c == 'a' || c == 'A') {
      Serial.print("A1=");
      Serial.println(analogRead(A1));
    }
  }
}
