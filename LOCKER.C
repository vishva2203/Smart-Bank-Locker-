#include <lpc21xx.h>
#include "lcdheader.h"    
#include "uartheader.h"
#include "keypad.h"
#include "gsm.h"
#include <string.h>

/* ---- Pin Definitions ---- */
#define M1      (1 << 20)   /* Motor pin 1  - P0.20 */
#define M2      (1 << 21)   /* Motor pin 2  - P0.21 */
#define BUZZER  (1 << 19)   /* Buzzer       - P0.19 */

/* ---- Configuration ---- */
#define OTP_EXPIRY_MS   30000   /* OTP valid for 30 seconds */
#define MAX_ATTEMPTS    3

/* ---- Globals ---- */
char password[]      = "2126";   /* Fixed master password */
char password_enter[5];
char otp_enter[5];
char otp[5];                     /* Generated OTP string (extern in gsm.h) */

int  attempts = 0;

/* ---- Function Prototypes ---- */
void timer1_init(void);
void generate_otp(void);
void get_password(char *s);
void get_otp(char *s);
int  otp_expired(unsigned int start_tick);
void buzzer_on(void);
void buzzer_off(void);
void locker_open(void);
void locker_close(void);
													   
/*=============================================================
   MAIN
=============================================================*/
int main(void)
{
    
    IODIR0 |= M1 | M2 | BUZZER;

    
    LCD_INIT();
    UART0_CONFIG();

    /* Start Timer1 as free-running counter for OTP seed
       Timer1 is NOT used by delay_ms (which uses Timer0).
       Prescaler = 0 ? increments every PCLK tick (15 MHz).
       After the scroll animation (~5-10 sec) T1TC will be
       a large, unpredictable value ? good entropy. */
    timer1_init();

    
    scroll_left_to_right(
        "Forti : A secure Two-factor authentication based bank locker access control system"
    );

    /* ---- Main Loop ---- */
    while (1)
    {
        unsigned int otp_start_tick;

        /* --- Step 1: Enter Password --- */
        LCD_COMMAND(0x01);
        LCD_STR("ENTER PASSWORD");
        LCD_COMMAND(0xC0);

        get_password(password_enter);

        if (strcmp(password_enter, password) == 0)
        {
            /* ---- Password Correct ---- */
            attempts = 0;

            /* --- Step 2: Generate OTP from Timer1 counter --- */
            generate_otp();

            /* --- Step 3: Send OTP via GSM --- */
            LCD_COMMAND(0x01);
            LCD_STR("SENDING OTP...");
            SEND_OTP_SMS();          /* sends otp[] string over UART0 to GSM */
            delay_ms(2000);

            otp_start_tick = T1TC;

            LCD_COMMAND(0x01);
            LCD_STR("ENTER OTP");
            LCD_COMMAND(0xC0);
            LCD_STR("(30 sec)");
            delay_ms(1000);

            LCD_COMMAND(0x01);
            LCD_STR("ENTER OTP:");
            LCD_COMMAND(0xC0);

            get_otp(otp_enter);

            /* --- Step 5: Check OTP expiry (Timer1 based) --- */
            if (otp_expired(otp_start_tick))
            {
                LCD_COMMAND(0x01);
                LCD_STR("OTP EXPIRED!");
                buzzer_on();
                delay_ms(3000);
                buzzer_off();
            }
            /* --- Step 6: Validate OTP --- */
            else if (strcmp(otp_enter, otp) == 0)
            {
                LCD_COMMAND(0x01);
                LCD_STR("ACCESS GRANTED");
                locker_open();

                LCD_COMMAND(0x01);
                LCD_STR("LOCKER OPENED");
                delay_ms(5000);      /* Door stays open 5 seconds */

                locker_close();

                LCD_COMMAND(0x01);
                LCD_STR("LOCKER CLOSED");
                delay_ms(2000);
            }
            else
            {
                LCD_COMMAND(0x01);
                LCD_STR("INVALID OTP!");
                buzzer_on();
                delay_ms(3000);
                buzzer_off();
            }
        }
        else
        {
            /* ---- Password Wrong ---- */
            attempts++;

            LCD_COMMAND(0x01);
            LCD_STR("WRONG PASSWORD");
            LCD_COMMAND(0xC0);
            LCD_STR("ACCESS DENIED");
            buzzer_on();
            delay_ms(3000);
            buzzer_off();

            if (attempts >= MAX_ATTEMPTS)
            {
                LCD_COMMAND(0x01);
                LCD_STR("SYSTEM LOCKED!");
                buzzer_on();
                SEND_ALERT_SMS();    /* Alert SMS to owner */
                delay_ms(5000);
                buzzer_off();
                while (1);           /* Hard lock – reset required */
            }
        }

        delay_ms(2000);
    }
}

/*=============================================================
   TIMER 1 INIT
   Free-running 32-bit counter used solely as OTP entropy source.
   Prescaler = 0  ?  increments every 1/15MHz = 66.7 ns
   After 5+ seconds it holds ~75,000,000 — unpredictable lower bits.
=============================================================*/
void timer1_init(void)
{
    T1TCR = 0x02;   /* Reset Timer1 */
    T1PR  = 0;      /* No prescaler ? max resolution */
    T1TCR = 0x00;  /* Timer mode (count PCLK edges) */
    T1TCR = 0x01;   /* Start Timer1 – runs freely forever */
}

/*=============================================================
   GENERATE OTP
   Uses T1TC (Timer1 counter) as a seed.
   XOR-folds multiple bit slices to spread entropy across bits.
   Result: 4-digit decimal string stored in otp[].
=============================================================*/
void generate_otp(void)
{
    unsigned int seed, mixed;
    int i, temp;

    seed  = T1TC;                            /* Read free-running counter    */

    /* Mix bits: XOR different shift offsets for better distribution */
    mixed = seed;
    mixed ^= (seed >> 3);
    mixed ^= (seed >> 7);
    mixed ^= (seed >> 13);
    mixed ^= (seed >> 17);
    mixed ^= (seed << 5);

    /* Mask to 16 bits then map to range 1000–9999 */
    mixed  = mixed & 0xFFFF;
    temp   = (mixed % 9000) + 1000;         /* Guaranteed 4 digits          */

    /* Convert integer ? 4-char string */
    for (i = 3; i >= 0; i--)
    {
        otp[i] = (char)((temp % 10) + '0');
        temp   = temp / 10;
    }
    otp[4] = '\0';
}

/*=============================================================
   OTP EXPIRY CHECK
   Returns 1 if more than OTP_EXPIRY_MS milliseconds have
   passed since otp_start_tick (measured in Timer1 ticks).
   Timer1 runs at 15 MHz so 1 ms = 15000 ticks.
=============================================================*/
int otp_expired(unsigned int start_tick)
{
    unsigned int elapsed_ticks = T1TC - start_tick;  /* handles 32-bit rollover */
    unsigned int expiry_ticks  = (unsigned int)(OTP_EXPIRY_MS) * 15000U;
    return (elapsed_ticks >= expiry_ticks) ? 1 : 0;
}

/*=============================================================
   GET PASSWORD  (4 digits, shown as '*' on LCD)
=============================================================*/
void get_password(char *s)
{
    int i;
    for (i = 0; i < 4; i++)
    {
        s[i] = (char)KEYPAD();
        LCD_DATA('*');
        delay_ms(200);
    }
    s[4] = '\0';
}

/*=============================================================
   GET OTP  (4 digits, shown as '*' on LCD)
=============================================================*/
void get_otp(char *s)
{
    int i;
    for (i = 0; i < 4; i++)
    {
        s[i] = (char)KEYPAD();
        LCD_DATA('*');
        delay_ms(200);
    }
    s[4] = '\0';
}

/*=============================================================
   BUZZER CONTROL
=============================================================*/
void buzzer_on(void)  { IOSET0 = BUZZER; }
void buzzer_off(void) { IOCLR0 = BUZZER; }

/*=============================================================
   MOTOR CONTROL  (L293D / relay driven)
   locker_open  : M1 HIGH, M2 LOW  ? CW rotation
   locker_close : M2 HIGH, M1 LOW  ? CCW rotation
=============================================================*/
void locker_open(void)
{
    IOSET0 = M1;
    IOCLR0 = M2;
    delay_ms(3000);   /* Run motor 3 sec to open bolt */
    IOCLR0 = M1;
}

void locker_close(void)
{
    IOSET0 = M2;
    IOCLR0 = M1;
    delay_ms(3000);   /* Run motor 3 sec to close bolt */
    IOCLR0 = M2;
}
