/* PIC16F877A, HI-TECH C PIC10/12/16 (MPLAB 8), 20 MHz.
 * Educational prototype, not a certified machine protection controller.
 * Default SIM_POTS=1: ACS712 20A DC current, voltage/gas potentiometers.
 * SIM_POTS=0: biased AC current and voltage waveforms (calibrate independently).
 * LCD LOAD means current detected, not proof of shaft rotation.
 * LCD NOCUR means relay commanded ON but current below detection threshold.
 * RC0 relay active high; RC1 buzzer active high; RB0 NC stop to GND;
 * RB1 NO restart to GND. Both have external 10k pullups.
 * I2C PCF8574 (not A) 0x27, DS1307 0x68. LCD RW grounded.
 */
#include <pic.h>
#define _XTAL_FREQ 20000000UL
__CONFIG(0x3F72); /* HS, WDT off, PWRT on, BOR on, LVP off, protection off */

typedef unsigned char u8;
typedef unsigned int u16;  /* 16 bits on HI-TECH PIC */
typedef unsigned long u32;
typedef signed long s32;

#define SIM_POTS        1  /* DC motor + simulated voltage and gas */
#define RTC_FORCE_SET   0
/* Initial RTC date/time in BCD. Edit for your lab demonstration. */
#define RTC_SEC  0x00
#define RTC_MIN  0x00
#define RTC_HOUR 0x10
#define RTC_DOW  0x03
#define RTC_DAY  0x22
#define RTC_MON  0x12
#define RTC_YEAR 0x26

#define TEMP_MAX 50u
#define CURRENT_MAX10 25u   /* 2.5 A DC (RMS in AC mode) */
#define LOAD_MIN10 2u       /* 0.2 A load detection and off-current interlock */
#define VOLT_MIN 200u
#define VOLT_MAX 250u
#define GAS_MAX  40u       /* % ADC full scale, NOT ppm or %LEL */
#define ADC_VREF_MV 5000UL
#define ACS_MV_PER_A 100UL /* ACS712ELCTR-20A-T, nominal */
#define ACS_ZERO 512       /* Calibrate ADC count with load DISCONNECTED */
#define ZMPT_ZERO 512
#define VOLT_CAL_NUM 230UL /* reference volts */
#define VOLT_CAL_DEN 100UL /* measured ADC RMS counts at reference volts */

#define F_TEMP  0x01
#define F_CURR  0x02
#define F_VLOW  0x04
#define F_VHIGH 0x08
#define F_GAS   0x10
#define F_STOP  0x20
#define F_ADC   0x40 /* AC clipping, or ADC conversion timeout */
#define F_RTC   0x80 /* RTC/I2C read failure */
#define LCD_ADDR 0x4E /* 0x27 << 1 */
#define RTC_W    0xD0
#define RTC_R    0xD1
#define VALID    0xA5
#define SLOTS    16u

static u16 temp_c, current10, volts;
static u8 gas, adc_bad, rtc_ok;
static u8 day, month, year, hour, minute, second;
static u8 next_slot, next_seq, lcd_ok;
static volatile u8 stop_event, relay_cmd;
static u8 armed, latched, reset_prev;
static u8 current_sample_cmd;
static u16 current_adc; /* raw averaged AN1 reading for diagnostics */

/* Write the entire port, not individual PORTC bits, to avoid PIC
   read-modify-write problems when toggling the buzzer and relay.
   MSSP and USART still control their configured peripheral pins. */
static void outputs(u8 relay_on, u8 buzzer_on)
{
    u8 old_gie = GIE;
    GIE = 0;
    if (stop_event || RB0 || INTF) {
        relay_on = 0;
        buzzer_on = 1;
    }
    relay_cmd = relay_on ? 1 : 0;
    PORTC = (relay_cmd ? 0x01 : 0) | (buzzer_on ? 0x02 : 0);
    GIE = old_gie;
}

void interrupt isr(void)
{
    if (INTF && INTE) {
        INTF = 0;
        stop_event = 1;
        relay_cmd = 0;
        PORTC = 0x02; /* relay off, buzzer on; full port write */
    }
}

static void init_hw(void)
{
    GIE = 0;
    PORTA = 0; PORTB = 0; PORTC = 0; PORTD = 0; PORTE = 0;
    TRISA = 0x3F; TRISB = 0xFF; TRISC = 0xD8;
    TRISD = 0xFC; TRISE = 0x07;
    CMCON = 0x07;
    ADCON1 = 0x80; /* right justified, AN0..AN7 analog, VDD/VSS */
    ADCON0 = 0x81; /* Fosc/32, ADC on, channel 0 */
    SSPSTAT = 0x80; /* standard speed I2C */
    SSPCON = 0x28; SSPCON2 = 0;
    SSPADD = 49; /* 20 MHz / (4*(49+1)) = 100 kHz */
    SPBRG = 129; TXSTA = 0x24; RCSTA = 0x90; /* 9600 8N1 */
    INTEDG = 1; INTF = 0; INTE = 1;
    stop_event = RB0 ? 1 : 0;
    relay_cmd = 0;
    PORTC = stop_event ? 0x02 : 0x00;
    GIE = 1;
}

static u16 adc(u8 channel)
{
    u16 wait = 6000;
    ADCON0 = (ADCON0 & 0xC7) | (channel << 3);
    __delay_us(25);
    ADCON0 |= 0x04; /* GO/DONE */
    while ((ADCON0 & 0x04) && --wait) {}
    if (ADCON0 & 0x04) { ADCON0 &= 0xFB; adc_bad = 1; return 0; }
    return ((u16)ADRESH << 8) | ADRESL;
}

#if SIM_POTS
/* DC current conversion. 2.5V at zero current, 100mV/A nominal.
   Integer result is tenths of an ampere, e.g. 15 = 1.5 A. */
static u16 dc_current_from_adc(u16 raw)
{
    u16 difference = raw >= ACS_ZERO ?
                     raw - ACS_ZERO : ACS_ZERO - raw;
    return (u16)(((u32)difference * ADC_VREF_MV * 10UL +
                   (1023UL * ACS_MV_PER_A) / 2UL) /
                   (1023UL * ACS_MV_PER_A));
}

static u16 read_dc_current10(void)
{
    u8 i;
    u16 reading;
    u32 total = 0;
    for (i=0; i<16; i++) {
        reading = adc(1);
        if (reading < 3 || reading > 1020) adc_bad = 1;
        total += reading;
        __delay_ms(1);
    }
    current_adc = (u16)((total + 8UL) / 16UL);
    return dc_current_from_adc(current_adc);
}
#endif

#if !SIM_POTS
static u16 root32(u32 n)
{
    u32 bitval = 1UL << 30, result = 0;
    while (bitval > n) bitval >>= 2;
    while (bitval) {
        if (n >= result + bitval) {
            n -= result + bitval;
            result = (result >> 1) + bitval;
        } else result >>= 1;
        bitval >>= 2;
    }
    return (u16)result;
}
#endif

static void sample_sensors(void)
{
    u8 i;
    u32 ts = 0, gs = 0;
#if !SIM_POTS
    u16 a, b, r;
    s32 x, y;
    u32 isq = 0, vsq = 0;
#endif
    current_sample_cmd = relay_cmd;
    adc_bad = 0;
    for (i=0; i<8; i++) { ts += adc(0); gs += adc(3); }
    temp_c = (u16)((ts * ADC_VREF_MV + 40920UL) / 81840UL);
    gas = (u8)((gs * 100UL + 4092UL) / 8184UL);
#if SIM_POTS
    current10 = read_dc_current10();
    volts = (u16)(((u32)adc(2) * 300UL + 511UL) / 1023UL);
#else
    /* Approximate RMS, 200 samples per channel, 50/60 Hz.
       Fixed zero offsets must be measured/calibrated. */
    for (i=0; i<200; i++) {
        a=adc(1); b=adc(2);
        current_adc=a; /* last raw AN1 sample in AC mode */
        if (a<3 || a>1020 || b<3 || b>1020) adc_bad=1;
        x=(s32)a-ACS_ZERO; y=(s32)b-ZMPT_ZERO;
        isq+=(u32)(x*x); vsq+=(u32)(y*y);
        __delay_ms(1);
    }
    r=root32(isq/200UL);
    current10=(u16)(((u32)r*ADC_VREF_MV*10UL) /
                          (1023UL*ACS_MV_PER_A));
    r=root32(vsq/200UL);
    volts=(u16)(((u32)r*VOLT_CAL_NUM + VOLT_CAL_DEN/2) / VOLT_CAL_DEN);
#endif
}

/* I2C master: bounded waits, returns 0 for failure/NACK. */
static u8 i2c_idle(void)
{
    u16 t=6000;
    while (((SSPCON2 & 0x1F) || (SSPSTAT & 0x04)) && --t) {}
    return t!=0;
}
static u8 i2c_done(void)
{
    u16 t=6000;
    while (!SSPIF && --t) {}
    if (!t) return 0;
    SSPIF=0; return 1;
}
static u8 i2c_start(u8 repeat)
{
    if (!i2c_idle()) return 0;
    SSPIF=0;
    if (repeat) RSEN=1; else SEN=1;
    return i2c_done();
}
static void i2c_stop(void)
{
    if (i2c_idle()) { SSPIF=0; PEN=1; (void)i2c_done(); }
}
static u8 i2c_write(u8 v)
{
    if (!i2c_idle()) return 0;
    SSPIF=0; SSPBUF=v;
    if (!i2c_done()) return 0;
    return !ACKSTAT;
}
static u8 i2c_read(u8 *v,u8 nack)
{
    if (!i2c_idle()) return 0;
    SSPIF=0; RCEN=1;
    if (!i2c_done()) return 0;
    *v=SSPBUF;
    ACKDT=nack; SSPIF=0; ACKEN=1;
    return i2c_done();
}

/* HD44780 LCD via PCF8574: P0=RS, P1 unused, P2=E,
   P3=backlight bit (not required in bare LCD), P4..P7=D4..D7. */
static void lcd_nibble(u8 nib,u8 rs)
{
    u8 v=(nib & 0xF0) | 0x08 | rs;
    if (!lcd_ok) return;
    if (!(i2c_start(0) && i2c_write(LCD_ADDR) &&
          i2c_write(v) && i2c_write(v|4) && i2c_write(v)))
        lcd_ok=0;
    i2c_stop();
}
static void lcd_send(u8 v,u8 rs)
{
    lcd_nibble(v,rs); lcd_nibble(v<<4,rs);
    __delay_us(50);
}
static void lcd_cmd(u8 c)
{
    lcd_send(c,0);
    if (c==1 || c==2) __delay_ms(2);
}
static void lcd_char(char c) { lcd_send((u8)c,1); }
static void lcd_text(const char *s) { while (*s) lcd_char(*s++); }
static void lcd_init(void)
{
    lcd_ok=1;
    __delay_ms(40);
    lcd_nibble(0x30,0); __delay_ms(5);
    lcd_nibble(0x30,0); __delay_us(150);
    lcd_nibble(0x30,0); __delay_us(150);
    lcd_nibble(0x20,0);
    lcd_cmd(0x28); lcd_cmd(0x0C); lcd_cmd(0x06); lcd_cmd(0x01);
}
static void lcd_num(u16 n,u8 digits)
{
    u16 div=1; u8 i;
    for(i=1;i<digits;i++) div*=10;
    while(div) { lcd_char('0'+(n/div)%10); div/=10; }
}

/* DS1307: BCD registers, 24-hour time. */
static u8 from_bcd(u8 b) { return (b>>4)*10+(b&15); }
static u8 rtc_set(void)
{
    u8 ok;
    ok=i2c_start(0) && i2c_write(RTC_W) && i2c_write(0) &&
       i2c_write(RTC_SEC) && i2c_write(RTC_MIN) && i2c_write(RTC_HOUR) &&
       i2c_write(RTC_DOW) && i2c_write(RTC_DAY) && i2c_write(RTC_MON) &&
       i2c_write(RTC_YEAR) && i2c_write(0);
    i2c_stop(); return ok;
}
static u8 rtc_read(void)
{
    u8 d[7],i,ok;
    ok=i2c_start(0) && i2c_write(RTC_W) && i2c_write(0) &&
       i2c_start(1) && i2c_write(RTC_R);
    if(ok) for(i=0;i<7;i++) {
        if(!i2c_read(&d[i],i==6)) { ok=0; break; }
    }
    i2c_stop();
    if(!ok || (d[0]&0x80) || (d[2]&0x40)) return 0;
    for(i=0;i<7;i++) if((d[i]&15)>9 || (d[i]>>4)>9) return 0;
    second=from_bcd(d[0]&0x7F); minute=from_bcd(d[1]&0x7F);
    hour=from_bcd(d[2]&0x3F); day=from_bcd(d[4]&0x3F);
    month=from_bcd(d[5]&0x1F); year=from_bcd(d[6]);
    return second<60 && minute<60 && hour<24 && day>=1 &&
           day<=31 && month>=1 && month<=12;
}

/* UART 9600, 8 data, no parity, one stop bit. */
static void uart_put(char c)
{
    while(!TXIF) {}
    TXREG=c;
}
static void uart_text(const char *s) { while(*s) uart_put(*s++); }
static void uart_num(u16 n,u8 digits)
{
    u16 div=1; u8 i;
    for(i=1;i<digits;i++) div*=10;
    while(div) { uart_put('0'+(n/div)%10); div/=10; }
}
static void uart_hex(u8 v)
{
    u8 a=v>>4,b=v&15;
    uart_put(a<10?'0'+a:'A'+a-10); uart_put(b<10?'0'+b:'A'+b-10);
}
static void uart_time(u8 d,u8 m,u8 y,u8 h,u8 mn,u8 s)
{
    if(!d || !m) { uart_text("RTC INVALID"); return; }
    uart_num(d,2); uart_put('/'); uart_num(m,2); uart_text("/20");
    uart_num(y,2); uart_put(' '); uart_num(h,2);
    uart_put(':'); uart_num(mn,2); uart_put(':'); uart_num(s,2);
}
static void uart_values(u16 t,u16 c,u16 v,u8 g)
{
    uart_text(" T="); uart_num(t,3); uart_text("C I=");
    uart_num(c/10,2); uart_put('.'); uart_num(c%10,1);
    uart_text("A V="); uart_num(v,4); uart_text("V G=");
    uart_num(g,3); uart_put('%');
}

/* Internal EEPROM, 16 x 16-byte circular log.
   byte 0 commit marker, 1 sequence, 2 fault mask,
   3..8 date/time, 9..14 readings little endian, 15 gas. */
static u8 ee_read(u8 address)
{
    while(WR) {}
    EEADR=address; EEPGD=0; RD=1; return EEDATA;
}
static void ee_write(u8 address,u8 value)
{
    u8 old_gie;
    while(WR) {}
    EEADR=address; EEDATA=value; EEPGD=0; WREN=1;
    old_gie=GIE; GIE=0;
    EECON2=0x55; EECON2=0xAA; WR=1;
    GIE=old_gie;
    while(WR) {}
    WREN=0;
}
static u16 ee_u16(u8 a)
{
    u16 low=ee_read(a);
    return low | ((u16)ee_read(a+1)<<8);
}
static void ee_put16(u8 a,u16 n)
{
    ee_write(a,(u8)n); ee_write(a+1,(u8)(n>>8));
}
static void history_init(void)
{
    u8 i,a,seq,delta,newest=0,found=0,slot=0;
    for(i=0;i<SLOTS;i++) {
        a=i*16;
        if(ee_read(a)==VALID) {
            seq=ee_read(a+1); delta=seq-newest;
            if(!found || (delta && delta<128)) {
                found=1; newest=seq; slot=i;
            }
        }
    }
    next_slot=found?((slot+1)&15):0;
    next_seq=found?(newest+1):0;
}
static void log_fault(u8 f)
{
    u8 a=next_slot*16;
    ee_write(a,0); /* invalidate until the record is complete */
    ee_write(a+1,next_seq); ee_write(a+2,f);
    ee_write(a+3,rtc_ok?day:0); ee_write(a+4,rtc_ok?month:0);
    ee_write(a+5,rtc_ok?year:0); ee_write(a+6,rtc_ok?hour:0);
    ee_write(a+7,rtc_ok?minute:0); ee_write(a+8,rtc_ok?second:0);
    ee_put16(a+9,temp_c); ee_put16(a+11,current10);
    ee_put16(a+13,volts); ee_write(a+15,gas);
    ee_write(a,VALID);
    next_slot=(next_slot+1)&15; next_seq++;
}
static void history_show(void)
{
    u8 i,a,found=0;
    uart_text("\r\n=== FAULT HISTORY ===\r\n");
    for(i=0;i<SLOTS;i++) {
        a=((next_slot+i)&15)*16;
        if(ee_read(a)!=VALID) continue;
        found=1;
        uart_time(ee_read(a+3),ee_read(a+4),ee_read(a+5),
                  ee_read(a+6),ee_read(a+7),ee_read(a+8));
        uart_text(" F=0x"); uart_hex(ee_read(a+2));
        uart_values(ee_u16(a+9),ee_u16(a+11),ee_u16(a+13),ee_read(a+15));
        uart_text("\r\n");
    }
    if(!found) uart_text("No faults recorded\r\n");
    uart_text("=====================\r\n");
}

static u8 faults(void)
{
    u8 f=0;
    if(temp_c>TEMP_MAX) f|=F_TEMP;
    if(current10>CURRENT_MAX10) f|=F_CURR;
    if(volts<VOLT_MIN) f|=F_VLOW;
    if(volts>VOLT_MAX) f|=F_VHIGH;
    if(gas>GAS_MAX) f|=F_GAS;
    if(RB0 || stop_event) f|=F_STOP;
    if(adc_bad) f|=F_ADC;
    if(!rtc_ok) f|=F_RTC;
    return f;
}
/* A current reading is only evidence of electrical load, not motion. */
static u8 unexpected_current(void)
{
    return !adc_bad && !relay_cmd && !current_sample_cmd &&
           current10 >= LOAD_MIN10;
}

static const char *status_label(void)
{
    if (latched || stop_event || RB0) return "TRIP ";
    if (!relay_cmd) {
        if (unexpected_current()) return "OFF+I";
        return "STOP ";
    }
    if (!RC0) return "PIN! ";
    if (current_sample_cmd != relay_cmd) return "WAIT ";
    if (current10 < LOAD_MIN10) return "NOCUR";
    return "LOAD ";
}

static void show_lcd(void)
{
    /* 16 chars per line: T:035C I:02.5A, V0230 G020 LOAD */
    lcd_cmd(0x80);
    lcd_text("T:"); lcd_num(temp_c,3); lcd_text("C I:");
    lcd_num(current10/10,2); lcd_char('.'); lcd_num(current10%10,1);
    lcd_text("A  ");
    lcd_cmd(0xC0);
    lcd_char('V'); lcd_num(volts,4); lcd_text(" G"); lcd_num(gas,3);
    lcd_char(' ');
    lcd_text(status_label());
}
static void show_uart(u8 f)
{
    if(rtc_ok) uart_time(day,month,year,hour,minute,second);
    else uart_text("RTC INVALID");
    uart_values(temp_c,current10,volts,gas);
    uart_text(" F=0x"); uart_hex(f);
    uart_text(" L=0x"); uart_hex(latched);
    uart_text(" CMD="); uart_put(relay_cmd?'1':'0');
    uart_text(" RC0="); uart_put(RC0?'1':'0');
    uart_text(" ADC1="); uart_num(current_adc,4);
    uart_text(" ST="); uart_text(status_label());
    if (unexpected_current()) uart_text(" OFF_CURRENT=1");
    if (relay_cmd && !RC0) uart_text(" CHECK_RC0");
    if(!lcd_ok) uart_text(" LCD ERR");
    uart_text("\r\n");
}

void main(void)
{
    u8 f,new_bits,pressed,key,i,tick=0;
    init_hw();
    lcd_init();
    if(RTC_FORCE_SET || !rtc_read()) (void)rtc_set();
    history_init();
    armed=0; latched=0; reset_prev=1; /* release, then press to start */
    uart_text("\r\nIndustrial Monitor - OFF. Press RESET when safe.\r\n");
    uart_text("H = history (only while OFF)\r\n");
    uart_text("CMD=relay request; RC0=pin; LOAD=current detected, not speed.\r\n");
    while(1) {
        sample_sensors();
        rtc_ok=rtc_read();
        f=faults();
        if(f) {
            armed=0;
            outputs(0,1);
            new_bits=f & (u8)~latched;
            latched|=f;
            if(new_bits) log_fault(f);
        }

        pressed=!RB1;
        if(pressed && !reset_prev && !armed &&
           !(f & (u8)~F_STOP) && !unexpected_current()) {
            /* No automatic restart. Reject open/pending emergency stop
               and unexpected off-state current (possible NC wiring). */
            GIE=0;
            if(!RB0 && !INTF) {
                stop_event=0; latched=0; armed=1;
            }
            GIE=1;
        }
        reset_prev=pressed;

        if(latched || stop_event || RB0 || unexpected_current()) {
            armed=0;
            outputs(0,1);
        } else outputs(armed,0);

        if (!relay_cmd) armed=0;
        RD0=relay_cmd && RC0; RD1=!RD0;
        f=faults(); /* refresh after manual restart */
        if(++tick>=3) { tick=0; show_lcd(); show_uart(f); }
        if(OERR) { CREN=0; CREN=1; }
        if(RCIF) {
            if(FERR) key=RCREG;
            else {
                key=RCREG;
                if(key=='H' || key=='h') {
                    if(!relay_cmd && !RC0) history_show();
                    else uart_text("Stop load before requesting history.\r\n");
                }
            }
        }
        for(i=0;i<10;i++) __delay_ms(10);
    }
}
