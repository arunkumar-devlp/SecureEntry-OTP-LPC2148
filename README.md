# SecureEntry-OTP-LPC2148
GSM-Based Two-Step Time-Limited Door Access System using LPC2148 and Embedded C
# SecureEntry OTP – GSM-Based Two-Step Time-Limited Door Access System

An embedded security project using the **NXP LPC2148 ARM7 microcontroller**, GSM communication, and OTP-based two-step authentication to control door access.

## 📁 Project Structure

```text
SecureEntry-OTP-LPC2148/
│
├── src/                  # Embedded C source and header files
│
├── keil_project/         # Keil uVision4 project files
│
├── hardware/             # Circuit diagrams and hardware connections
│
├── media/                # Project photographs and demonstration videos
│
├── documentation/        # Project reports and technical documentation
│
└── README.md             # Project overview
```

## 🎯 Project Objective

The objective is to develop a GSM-based secure door access system using two-step authentication.

The system verifies a registered User ID and a One-Time Password (OTP) sent to the user's registered mobile number. Door access is granted only after successful OTP verification.

## ✨ Key Features

- User ID-based authentication.
- OTP generation and SMS delivery through a GSM module.
- Time-limited OTP verification.
- Automatic OTP expiration.
- Secure door unlocking using a DC motor and motor driver.
- User management through the keypad.
- Remote access BLOCK and UNBLOCK through SMS commands.
- External SPI EEPROM for user data storage.
- LCD-based system status and user interaction.

## 🔧 Hardware Requirements

| Component | Purpose |
|---|---|
| LPC2148 | Main ARM7 microcontroller |
| SIMCOM A7662 GSM module | SMS communication |
| 16×2 LCD | User interface |
| 4×4 Matrix Keypad | User input |
| AT25LC512 SPI EEPROM | Non-volatile data storage |
| L293D motor driver | DC motor control |
| DC Motor | Door locking mechanism |
| Switch | External interrupt/user management input |

## 💻 Software and Tools

- Embedded C
- Keil µVision 4
- Flash Magic
- Proteus (simulation and debugging)
- ARM7 LPC2148

## ⚙️ Working Principle

1. The system initializes the LCD, keypad, UART, SPI EEPROM, RTC and other peripherals.
2. The user enters a registered User ID using the keypad.
3. The controller checks the user information.
4. A time-limited OTP is generated.
5. The GSM module sends the OTP to the registered mobile number.
6. The user enters the received OTP through the keypad.
7. The controller verifies the OTP and its validity period.
8. If verification succeeds, the door access mechanism is activated.
9. If verification fails or the OTP expires, access is denied.
10. Authorized SMS commands can BLOCK or UNBLOCK a user's access.

## 🔌 Hardware Pin Mapping

The project uses a dedicated LPC2148 pin mapping.

Important connections:

| Peripheral | LPC2148 connection |
|---|---|
| LCD RS | P0.16 |
| LCD EN | P0.17 |
| LCD RW | P0.18 |
| LCD D6 | P0.19 |
| GSM UART0 TXD | P0.0 |
| GSM UART0 RXD | P0.1 |
| Keypad rows | P1.16–P1.19 |
| Keypad columns | P1.20–P1.23 |
| External switch / EINT1 | P0.3 |

Refer to the `hardware/` directory for the complete circuit and connection details.

## 🛠️ Build and Programming

1. Open the Keil uVision4 project.
2. Check the target microcontroller configuration for LPC2148.
3. Verify the source and header file paths.
4. Build the project and resolve any compiler or linker errors.
5. Generate the HEX file.
6. Use Flash Magic to program the LPC2148 hardware.
7. Connect the required peripherals and test the system.

**Controller clock configuration:** 12 MHz crystal, 60 MHz CCLK and 15 MHz PCLK.

## 🧪 Testing

The following functional tests are intended for project validation:

- Registered and unregistered User ID.
- Correct and incorrect OTP.
- OTP expiration.
- Successful door access.
- GSM SMS delivery.
- Remote BLOCK and UNBLOCK commands.
- EEPROM read/write operations.
- Keypad and LCD operation.

Actual test results should be documented in `documentation/` after verification on the hardware.

## 🔐 Security Notes

- Do not publish real mobile numbers, passwords, OTPs or SIM credentials.
- Register actual user details on the device rather than committing private information to the public repository.
- Keep hardware-specific configuration and credentials out of public source files.

## 👨‍💻 Author

**J Arun Kumar**

Embedded Systems | ARM7 | LPC2148 | Embedded C

GitHub: [arunkumar-devlp](https://github.com/arunkumar-devlp)

---

*This project is developed for embedded systems learning and practical implementation of GSM-based two-step authentication.*
