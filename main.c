#include "lcd.h"
#include "avr.h"
#include <math.h>
#include <avr/io.h>
#include <avr/eeprom.h>
#include <string.h>
#include <stdio.h>

#define PASSWORD_LENGTH 4
#define MAX_RECENT_PASSWORDS 3

#define EEPROM_HEAD_ADDR 0x010
#define EEPROM_RING_START 0x020
#define LOCKED_STATE 0
#define UNLOCKED_STATE 1

char EEMEM saved_passwords[3][PASSWORD_LENGTH];
char input_buffer[PASSWORD_LENGTH + 1];
char keypad[16] = {'1', '2', '3', 'A', '4', '5', '6', 'B', '7','8', '9', 'C','*','0','#','D'};
uint8_t input_index = 0;
int system_state = UNLOCKED_STATE;

int tempo = 0;
int pitch = 0;
int attempts = 0;

typedef enum {
	A = 0, As = 1, B = 2, C = 3, Cs = 4, D = 5, Ds = 6, Ee = 7, F = 8, Fs = 9,
	G = 10, Gs = 11, O
} Note;

typedef enum {
	W = 1, H = 2, Q = 4, E = 8
} Duration;

typedef struct{
	Note note;
	Duration duration;
	int afreq;
} PlayingNote;

PlayingNote failure[] = {
	{Ee, Q, 1},
	{Ds, Q, 1},
	{D, W, 1}
};

PlayingNote locked[] = {
	{G, Q, 1},
	{F, Q, 1},
	{D, W, 1}
};

PlayingNote success[] = {
	{C, Q, 1},
	{Ee, Q, 1},
	{G, W, 1}
};

void play_note(const PlayingNote * note, int bpm){
	// bpm / 60 -> beats per second
	float tempo_duration = (note->duration * pow(2, tempo));
	int note_duration = ((20000.0 / tempo_duration)*60)/bpm;
	if(note->note == O){
		avr_wait2(note_duration);
		return;
	}
	float frequency = (pow(2.0,(note->note/12.0)) * (110*pow(2.0,note->afreq + pitch)));
	int TH, TL;
	TH = TL = (10000/ frequency);
	int i;
	int k = note_duration / (TH + TL);
	for(i = 0; i < k; ++i){
		SET_BIT(PORTB, 3);
		avr_wait2(TH);
		CLR_BIT(PORTB, 3);
		avr_wait2(TL);
	}
}

void play_song(const PlayingNote song[], int length, int bpm){
	int i;
	for(i = 0; i < length; ++i){
		play_note(&song[i], bpm);
	}
}

void
avr_wait2(unsigned short usec)
{
	TCCR0 = 2;
	while (usec--) {
		TCNT0 = (unsigned char)(256 - (XTAL_FRQ / 8) * 0.00005);
		SET_BIT(TIFR, TOV0);
		WDR();
		while (!GET_BIT(TIFR, TOV0));
	}
	TCCR0 = 0;
}

void play_lock(){
	play_song(locked, 3, 120);
}

void play_success(){
	play_song(success,3, 120);
	attempts = 0;
}
void play_failure(){
	play_song(failure, 3, 120);
	attempts += 1;
}

void
avr_wait(unsigned short msec)
{
	TCCR0 = 3;
	while (msec--) {
		TCNT0 = (unsigned char)(256 - (XTAL_FRQ / 64) * 0.001);
		SET_BIT(TIFR, TOV0);
		WDR();
		while (!GET_BIT(TIFR, TOV0));
	}
	TCCR0 = 0;
}

int is_pressed(int r, int c) {
	DDRC = 0;                  // Set all PORTC pins to input
	PORTC = 0;                 // Disable pull-ups
	SET_BIT(DDRC, r);          // Set row pin as output
	CLR_BIT(PORTC, r);         // Drive row pin LOW

	SET_BIT(PORTC, c + 4);     // Enable pull-up on column pin
	avr_wait(5);               // Small delay for signal stabilization

	if (GET_BIT(PINC, c + 4) == 0) { // If column pin is pulled LOW
		return 1;             // Key is pressed
	}
	return 0;
}

int get_key(){
	int i, j;
	for(i = 0; i < 4; ++i){
		for(j = 0; j < 4; ++j){
			if(is_pressed(i, j)) return i * 4 + j + 1;
		}
	}
	return 0;
}

void add_to_used_passwords(char *new_pass) {
	char temp[PASSWORD_LENGTH];
	uint8_t head = eeprom_read_byte((uint8_t*)EEPROM_HEAD_ADDR);

	for (int i = 0; i < MAX_RECENT_PASSWORDS; ++i) {
		uint16_t addr = EEPROM_RING_START + i * PASSWORD_LENGTH;
		eeprom_read_block(temp, (void*)addr, PASSWORD_LENGTH);
		// Checks if the password inputted is already stored
		if (memcmp(temp, new_pass, PASSWORD_LENGTH) == 0) {
			return;
		}
	}

	uint16_t addr = EEPROM_RING_START + head * PASSWORD_LENGTH;
	eeprom_update_block(new_pass, (void*)addr, PASSWORD_LENGTH);

	head = (head + 1) % MAX_RECENT_PASSWORDS;
	eeprom_update_byte((uint8_t*)EEPROM_HEAD_ADDR, head);
}

int is_previously_used(char* new_password){
	char temp[PASSWORD_LENGTH];
	for(int i = 0; i<3;++i){
		eeprom_read_block((void*)temp, (const void*)saved_passwords[i], PASSWORD_LENGTH);
		if (memcmp(temp, new_password, PASSWORD_LENGTH) == 0) {
			return 1;
		}
	}
	return 0;
}

int is_current_password(char* input){
	char latest[PASSWORD_LENGTH];
	eeprom_read_block(latest, saved_passwords[0], PASSWORD_LENGTH);
	return memcmp(input, latest, PASSWORD_LENGTH) == 0;
}

void invalidate_curr_password(){
	char last[PASSWORD_LENGTH];
	for(int i = 0; i<2; ++i){
		char temp[PASSWORD_LENGTH];
		eeprom_read_block(temp, saved_passwords[i+1], PASSWORD_LENGTH);
		eeprom_update_block(temp, saved_passwords[i], PASSWORD_LENGTH);
	}
	memset(last, 0xFF, PASSWORD_LENGTH);
	eeprom_update_block(last, saved_passwords[2], PASSWORD_LENGTH);
}

void store_new_password(char *new_password) {
	for (int i = 2; i > 0; --i) {
		char temp[PASSWORD_LENGTH];
		eeprom_read_block(temp, saved_passwords[i - 1], PASSWORD_LENGTH);
		eeprom_update_block(temp, saved_passwords[i], PASSWORD_LENGTH);
	}
	eeprom_update_block(new_password, saved_passwords[0], PASSWORD_LENGTH);
}

void prompt_password(void){
	lcd_clr();
	char * buffer1 = "Enter password:";
	lcd_pos(0, 0);
	lcd_puts2(buffer1);
}

int passwordMatches(char * password){
	return memcmp(input_buffer, password, PASSWORD_LENGTH) == 0;
}

void reset_eeprom(void) {
	for (int i = 0; i <= E2END; ++i) {
		eeprom_update_byte((uint8_t*)i, 0xFF);  
	}
}

/*int anyPasswordMatching(){
	char temp[PASSWORD_LENGTH];
	for(int i = 0; i < 3; ++i){
		eeprom_read_block(temp, saved_passwords[i], PASSWORD_LENGTH);
		if(passwordMatches(temp)){
			return 1;
		}
	}
	return 0;
}*/

// check for password existing
int passwordExists(){
	char test[PASSWORD_LENGTH];
	eeprom_read_block(test, saved_passwords[0], PASSWORD_LENGTH);
	for(int i = 0; i < PASSWORD_LENGTH; ++i){
		if(test[i] == 0xFF || test[i] =='\0') return 0;
	}
	return 1;
}

void wait_for_key_release(){
	while(get_key() != '\0');
}

int main(void)
{
	DDRB = 8;
	int setting_mode = 0;
	int input_complete = 0;
	
	lcd_init();
	reset_eeprom();
	lcd_puts2("Unlocked");
	char key = '\0';
	int is_locked = 0;
	int lockout = 0;
	
	int l_timer = 0;
	char * timer_output = "";
	int j = 0;
	
    while (1) {
		
		char value = get_key();
		if(!lockout){
			if(value != 0) {
				key = keypad[value-1];
				wait_for_key_release();
			}
			if(!is_locked && key == 'D'){
				if(passwordExists()){
					is_locked = 1;
					lcd_clr();
					lcd_puts2("System locked");
					play_lock();
					avr_wait(1000);
					prompt_password();
				}else{
					lcd_clr();
					lcd_puts2("No password set");
					avr_wait(1000);
					lcd_clr();
					lcd_puts2("Unlocked");
				}
				key = '\0';
				continue;
			}
			if(key == '#' && input_index == 0 && !is_locked){
				setting_mode = 1;
				lcd_clr();
				lcd_puts2("New: ");
				lcd_pos(1, 0);
				key = '\0';
				continue;
			}
			if(key != '\0' && key != '#' && key != 'D' && input_index < PASSWORD_LENGTH){
				input_buffer[input_index] = key;
				input_index++;
				
				lcd_pos(1,0);
				lcd_puts2(input_buffer);

				if(input_index == PASSWORD_LENGTH){
					input_complete = 1;
					input_buffer[PASSWORD_LENGTH] = '\0';
				}
			}
			if(input_complete){
				
				lcd_clr();
				if(setting_mode){
					if(is_previously_used(input_buffer)){
						lcd_puts2("Already used");
						}else{
						store_new_password(input_buffer);
						add_to_used_passwords(input_buffer);
						lcd_puts2("Password saved");
					}
					avr_wait(1000);
					setting_mode = 0;
					lcd_clr();
					lcd_puts2("Locked");
					}else{
					if(is_locked){
						if(is_current_password(input_buffer)){
							lcd_puts2("Unlocked");
							is_locked = 0;
							play_success();
							invalidate_curr_password();
							add_to_used_passwords(input_buffer);
						}else{
							lcd_puts2("Wrong Password");
							play_failure();
						}
						}else{
						lcd_puts2("Already Unlocked");
					}
					avr_wait(1000);
				}
				input_index = 0;
				input_complete = 0;
				memset(input_buffer, 0, sizeof(input_buffer));
				lcd_clr();
				
				if(is_locked) prompt_password();
				else lcd_puts2("Unlocked");
				if(attempts >= 3){
					lockout = 1;
					l_timer = 30;
				}

			}
		}else{
			lcd_clr();
			sprintf(timer_output, "Timer: %d", l_timer);
			lcd_puts2(timer_output);
			if(j == 5){
				j = 0;
				l_timer -= 1;
			}else j += 1;
			if(l_timer <= 0){
				lockout = 0;
				attempts = 0;
				lcd_clr();
			}
		}
		avr_wait(100);
		key = '\0';
    }
}

