# AVR Password Lock System

This project is an embedded password lock system built in C for the ATmega32 microcontroller. It uses a 4x4 keypad for user input, an LCD for status messages, EEPROM for password storage, and a buzzer for sound feedback.

The system allows the user to set a 4-character password, lock the system, unlock it with the current password, and prevent reuse of recently used passwords. It also includes a lockout timer after multiple failed attempts.

## Features

- 4-digit password input using a keypad
- LCD status display
- EEPROM password storage
- Tracks recently used passwords
- Prevents password reuse
- Lock and unlock system states
- Buzzer feedback for lock, success, and failure
- 30-second lockout after 3 failed attempts

## Hardware Used

- ATmega32 microcontroller
- 4x4 matrix keypad
- LCD display
- Buzzer or speaker
- AVR development environment

## Controls

- `#` enters password setup mode when unlocked
- `D` locks the system if a password exists
- Keypad digits/buttons enter the password
