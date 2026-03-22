//   ULTIMATE DROWSINESS CAR
// Created and executed by
//                         - Khush Goyani
//                         - Nihar Bambhroliya


// Ultrasonic pins
#define TRIG_LEFT   7
#define ECHO_LEFT   8
#define TRIG_RIGHT  A0
#define ECHO_RIGHT  A1
#define TRIG_FRONT  A2
#define ECHO_FRONT  A3

// Outputs
#define BUZZER          4       
#define LEFT_INDICATOR  2
#define RIGHT_INDICATOR 12  

// Motor pins
#define MOTOR_LEFT_IN1   9  
#define MOTOR_LEFT_IN2   10  
#define MOTOR_LEFT_EN    11  
#define MOTOR_RIGHT_IN3  5    
#define MOTOR_RIGHT_IN4  6    
#define MOTOR_RIGHT_EN   3    

// ================== CONSTANTS ==================
const int OBSTACLE_DISTANCE = 30;       
const int MOTOR_SPEED = 200;            
const unsigned long RAMP_DOWN_MS = 3000;

const int HYSTERESIS = 5;

// Variables
bool isDrowsy = false;
unsigned long rampStartTime = 0;
unsigned long lastDebugTime = 0;
unsigned long lastDrowsyBeep = 0;
unsigned long lastReverseBlink = 0;

const long drowsyBeepInterval = 400;
const long reverseBlinkInterval = 1000;
bool drowsyBuzzerState = false;
bool reverseLedState = false;

float temp = 20.0;

void setup() {
  Serial.begin(9600);    
  
  // Ultrasonic pins
  pinMode(TRIG_LEFT,  OUTPUT);   pinMode(ECHO_LEFT,  INPUT);
  pinMode(TRIG_RIGHT, OUTPUT);   pinMode(ECHO_RIGHT, INPUT);
  pinMode(TRIG_FRONT, OUTPUT);   pinMode(ECHO_FRONT, INPUT);
  
  pinMode(BUZZER,          OUTPUT);
  pinMode(LEFT_INDICATOR,  OUTPUT);
  pinMode(RIGHT_INDICATOR, OUTPUT);
  
  // Motor pins
  pinMode(MOTOR_LEFT_IN1,  OUTPUT);
  pinMode(MOTOR_LEFT_IN2,  OUTPUT);
  pinMode(MOTOR_LEFT_EN,   OUTPUT);
  pinMode(MOTOR_RIGHT_IN3, OUTPUT);
  pinMode(MOTOR_RIGHT_IN4, OUTPUT);
  pinMode(MOTOR_RIGHT_EN,  OUTPUT);

  stopMotors();
  digitalWrite(BUZZER, LOW);
  digitalWrite(LEFT_INDICATOR, LOW);
  digitalWrite(RIGHT_INDICATOR, LOW);

  Serial.println("🚗 ARDUINO UNO VERSION READY - Motors should run SMOOTHLY");
}

void loop() {
  long frontDistance = getDistance(TRIG_FRONT, ECHO_FRONT);
  long leftDistance  = getDistance(TRIG_LEFT,  ECHO_LEFT);
  long rightDistance = getDistance(TRIG_RIGHT, ECHO_RIGHT);

  // Throttled debug
  if (millis() - lastDebugTime > 500) {
    Serial.print("F:"); Serial.print(frontDistance);
    Serial.print(" L:"); Serial.print(leftDistance);
    Serial.print(" R:"); Serial.print(rightDistance);
    Serial.print(" Drowsy:"); Serial.print(isDrowsy ? "YES" : "NO");
    Serial.print(" Speed:"); Serial.println(getCurrentSpeed());
    lastDebugTime = millis();
  }

  // Read drowsiness commands from Python
  while (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == 'D' || cmd == 'd') {
      if (!isDrowsy) {
        isDrowsy = true;
        rampStartTime = millis();
        Serial.println("🚨 DROWSY → 3s ramp to stop");
      }
    }
    else if (cmd == 'A' || cmd == 'a') {
      isDrowsy = false;
      Serial.println("✅ Alert → Full speed");
      digitalWrite(BUZZER, LOW);
      digitalWrite(LEFT_INDICATOR, LOW);
      digitalWrite(RIGHT_INDICATOR, LOW);
    }
  }

  digitalWrite(BUZZER, LOW);
  digitalWrite(LEFT_INDICATOR, LOW);
  digitalWrite(RIGHT_INDICATOR, LOW);

  // ================== 3-SENSOR AVOIDANCE LOGIC ==================
  if (frontDistance < OBSTACLE_DISTANCE) {
    if (leftDistance > OBSTACLE_DISTANCE + HYSTERESIS) {
      turnLeft();
      digitalWrite(LEFT_INDICATOR, HIGH);
      digitalWrite(BUZZER, HIGH);
    } 
    else if (rightDistance > OBSTACLE_DISTANCE + HYSTERESIS) {
      turnRight();
      digitalWrite(RIGHT_INDICATOR, HIGH);
      digitalWrite(BUZZER, HIGH);
    } 
    else {
      reverse();
      digitalWrite(BUZZER, HIGH);
    }
  } 
  else if (leftDistance < OBSTACLE_DISTANCE && rightDistance < OBSTACLE_DISTANCE) {
    stopMotors();
    digitalWrite(LEFT_INDICATOR, HIGH);
    digitalWrite(RIGHT_INDICATOR, HIGH);
    digitalWrite(BUZZER, HIGH);
  } 
  else if (leftDistance < OBSTACLE_DISTANCE) {
    turnRight();
    digitalWrite(RIGHT_INDICATOR, HIGH);
    digitalWrite(BUZZER, HIGH);
  } 
  else if (rightDistance < OBSTACLE_DISTANCE) {
    turnLeft();
    digitalWrite(LEFT_INDICATOR, HIGH);
    digitalWrite(BUZZER, HIGH);
  } 
  else {
    forward();
  }

  // Reverse blinking when boxed in
  if (frontDistance < OBSTACLE_DISTANCE && 
      leftDistance  < OBSTACLE_DISTANCE && 
      rightDistance < OBSTACLE_DISTANCE) {
    unsigned long now = millis();
    if (now - lastReverseBlink >= reverseBlinkInterval) {
      lastReverseBlink = now;
      reverseLedState = !reverseLedState;
      digitalWrite(LEFT_INDICATOR,  reverseLedState);
      digitalWrite(RIGHT_INDICATOR, reverseLedState);
    }
  }

  // Drowsy pulsing (only when no obstacles)
  if (isDrowsy && frontDistance >= OBSTACLE_DISTANCE && 
      leftDistance >= OBSTACLE_DISTANCE && rightDistance >= OBSTACLE_DISTANCE) {
    unsigned long now = millis();
    if (now - lastDrowsyBeep >= drowsyBeepInterval) {
      lastDrowsyBeep = now;
      drowsyBuzzerState = !drowsyBuzzerState;
      digitalWrite(BUZZER,          drowsyBuzzerState);
      digitalWrite(LEFT_INDICATOR,  drowsyBuzzerState);
      digitalWrite(RIGHT_INDICATOR, drowsyBuzzerState);
    }
  }

  delay(70);  
}

// ================== DISTANCE MEASUREMENT ==================
long getDistance(int trigPin, int echoPin) {
  long total = 0;
  int valid = 0;
  
  for (int i = 0; i < 8; i++) {
    digitalWrite(trigPin, LOW);  delayMicroseconds(3);
    digitalWrite(trigPin, HIGH); delayMicroseconds(10);
    digitalWrite(trigPin, LOW);
    
    // timeout ~35 ms 
    long dur = pulseIn(echoPin, HIGH, 35000UL);
    
    if (dur > 0 && dur < 35000) {
      total += dur;
      valid++;
    }
    delayMicroseconds(800);
  }
  
  if (valid == 0) return 999;
  
  float speedSound = 0.0343 + (0.0006 * (temp - 20.0));
  long dist = ((total / valid) * speedSound) / 2;
  
  if (dist < 2)  return 2;
  if (dist > 400) return 400;
  return dist;
}

// ================== SMOOTH SPEED RAMP ==================
int getCurrentSpeed() {
  if (!isDrowsy) return MOTOR_SPEED;
  unsigned long elapsed = millis() - rampStartTime;
  if (elapsed >= RAMP_DOWN_MS) return 0;
  float factor = 1.0 - ((float)elapsed / RAMP_DOWN_MS);
  return (int)(MOTOR_SPEED * factor);
}

// ================== MOTOR CONTROL ==================
void forward() {
  int spd = getCurrentSpeed();
  if (spd == 0) { stopMotors(); return; }
  
  analogWrite(MOTOR_LEFT_EN,  spd);
  analogWrite(MOTOR_RIGHT_EN, spd);
  digitalWrite(MOTOR_LEFT_IN1, HIGH); digitalWrite(MOTOR_LEFT_IN2, LOW);
  digitalWrite(MOTOR_RIGHT_IN3, HIGH); digitalWrite(MOTOR_RIGHT_IN4, LOW);
}

void turnLeft() {
  int spd = getCurrentSpeed();
  if (spd == 0) { stopMotors(); return; }
  
  analogWrite(MOTOR_LEFT_EN,  spd / 2);
  analogWrite(MOTOR_RIGHT_EN, spd);
  digitalWrite(MOTOR_LEFT_IN1, LOW);  digitalWrite(MOTOR_LEFT_IN2, HIGH);
  digitalWrite(MOTOR_RIGHT_IN3, HIGH); digitalWrite(MOTOR_RIGHT_IN4, LOW);
}

void turnRight() {
  int spd = getCurrentSpeed();
  if (spd == 0) { stopMotors(); return; }
  
  analogWrite(MOTOR_LEFT_EN,  spd);
  analogWrite(MOTOR_RIGHT_EN, spd / 2);
  digitalWrite(MOTOR_LEFT_IN1, HIGH); digitalWrite(MOTOR_LEFT_IN2, LOW);
  digitalWrite(MOTOR_RIGHT_IN3, LOW);  digitalWrite(MOTOR_RIGHT_IN4, HIGH);
}

void reverse() {
  int spd = MOTOR_SPEED;  
  analogWrite(MOTOR_LEFT_EN,  spd);
  analogWrite(MOTOR_RIGHT_EN, spd);
  digitalWrite(MOTOR_LEFT_IN1, LOW);  digitalWrite(MOTOR_LEFT_IN2, HIGH);
  digitalWrite(MOTOR_RIGHT_IN3, LOW); digitalWrite(MOTOR_RIGHT_IN4, HIGH);
}

void stopMotors() {
  analogWrite(MOTOR_LEFT_EN,  0);
  analogWrite(MOTOR_RIGHT_EN, 0);
  digitalWrite(MOTOR_LEFT_IN1, LOW); digitalWrite(MOTOR_LEFT_IN2, LOW);
  digitalWrite(MOTOR_RIGHT_IN3, LOW); digitalWrite(MOTOR_RIGHT_IN4, LOW);
}