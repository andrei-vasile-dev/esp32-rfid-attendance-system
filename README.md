
***

# IoT RFID Attendance System

A compact, ESP32-based IoT solution designed for tracking employee attendance. This system integrates hardware sensors with a web-based management interface and real-time data transmission via MQTT.

## 🚀 Overview
The system allows users to "Check-In" or "Check-Out" by scanning an RFID tag and confirming the action with a physical button. It features a dual-layer logging mechanism: local storage via **LittleFS** for persistence and remote monitoring via **MQTT**.

## ✨ Key Features
*   **Secure Validation:** Matches scanned UIDs against a local database.
*   **State Machine Logic:** Prevents accidental double-scans and handles a 10-second confirmation window.
*   **Web Dashboard:** Real-time log viewing and card management (add/delete) through a responsive web interface.
*   **Visual & Audio Feedback:** Uses an RGB LED (status colors) and a buzzer (error alerts).
*   **MQTT Integration:** Publishes events in JSON format to a broker for external system integration.

## 🛠️ Technical Stack
*   **Microcontroller:** ESP32 (Lolin)
*   **Communication:** Wi-Fi, SPI (RFID), MQTT (PubSubClient)
*   **Storage:** LittleFS (Internal Flash)
*   **Frontend:** HTML5, CSS3, JavaScript (Async/Fetch API)
*   **Time Sync:** NTP (Network Time Protocol)

## 📸 System Preview

| Hardware Setup 1 | Hardware Setup 2 |
| :---: | :---: |
| <img src="images/image1.jpeg" width="400" alt="Hardware Setup 1"> | <img src="images/image2.jpeg" width="400" alt="Hardware Setup 2"> |
| **User Interface** | **Card Management** |
| <img src="images/image3.jpg" width="400" alt="Web UI Status"> | <img src="images/image4.jpg" width="400" alt="Web UI Management"> |


## 📂 Project Structure
*   `esp32_rfid_attendance/esp32_rfid_attendance.ino`: Core logic, state machine, and peripheral control.
*   **`data/` (LittleFS Storage)**
    *   `index.html` & `cards.html` — The web-based user interface.
    *   `config/cards.txt` — **Authorized UID Database:** Stores the list of registered RFID tags.
    *   `logs/access_log.txt` — **System Logs:** Local history of all Check-In/Out events.
*   `docs/` — Detailed technical documentation in **Romanian**.

## ⚙️ How it Works
1.  **Idle State:** System waits for an RFID tag.
2.  **Scan:** If the UID is found in `cards.txt`, the LED turns **blue** (waiting for confirmation).
3.  **Confirmation:** Pressing the physical button within 10 seconds logs the action as "CHECK-IN" or "CHECK-OUT" based on the user's previous state.
4.  **Feedback:** **Green** LED for success; **Red** LED and buzzer for errors or invalid cards.
5.  **Logging:** Data is saved to `/logs/access_log.txt` and sent to the MQTT broker.

## 📝 Documentation
For a deep dive into the hardware wiring and software implementation, please refer to the documentation provided in the `docs` folder (Available in Romanian).

---
*Developed as a university project for "Special Computing Infrastructures".*
