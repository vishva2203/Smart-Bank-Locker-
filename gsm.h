#ifndef GSM_H
#define GSM_H

extern char otp[5];   /* Defined in locker.c */

void SEND_OTP_SMS(void);
void SEND_ALERT_SMS(void);


void SEND_OTP_SMS(void)
{
    /* Ping module */
    UART0_STR("AT\r\n");
    delay_ms(1000);

    /* Text mode */
    UART0_STR("AT+CMGF=1\r\n");
    delay_ms(1000);

    /* Destination number  ? change to actual user number */
    UART0_STR("AT+CMGS=\"+918903537875\"\r\n");
    delay_ms(1000);

    /* Message body */
    UART0_STR("FORTI LOCKER ALERT\r\n");
    UART0_STR("Your One-Time Password is: ");
    UART0_STR(otp);
    UART0_STR("\r\nValid for 30 seconds. Do NOT share.\r\n");

    /* Ctrl+Z  ? triggers GSM to send the SMS */
    UART0_TX(0x1A);
    delay_ms(5000);   /* Wait for module to finish sending */
}

/*-------------------------------------------------------------
   SEND_ALERT_SMS
   Sent when 3 consecutive wrong passwords are entered.
-------------------------------------------------------------*/
void SEND_ALERT_SMS(void)
{
    UART0_STR("AT\r\n");
    delay_ms(1000);

    UART0_STR("AT+CMGF=1\r\n");
    delay_ms(1000);

    UART0_STR("AT+CMGS=\"+918903537875\"\r\n");
    delay_ms(1000);

    UART0_STR("FORTI LOCKER SECURITY ALERT!\r\n");
    UART0_STR("3 failed password attempts detected.\r\n");
    UART0_STR("System is now LOCKED. Immediate attention required.\r\n");

    UART0_TX(0x1A);
    delay_ms(5000);
}

#endif /* GSM_H */
