
/*
 *   O2EM Free Odyssey2 / Videopac+ Emulator
 *
 *   Created by Daniel Boris <dboris@comcast.net>  (c) 1997,1998
 *
 *   Developed by Andre de la Rocha   <adlroc@users.sourceforge.net>
 *             Arlindo M. de Oliveira <dgtec@users.sourceforge.net>
 *
 *   http://o2em.sourceforge.net
 *
 *
 *
 *   Main O2 machine emulation
 */

#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include "audio.h"
#include "cpu.h"
#include "keyboard.h"
#include "config.h"
#include "vdc.h" 
#include "vpp.h"
#include "voice.h"
#include "vmachine.h"
#include "c7010.h"
#include "c7010_pal.h"

#include "wrapalleg.h"
#include <libretro.h>
extern unsigned char key[512];

static uint8_t x_latch,y_latch;
static uint8_t line_count;
static int romlatch = 0;
int fps             = FPS_NTSC;

static uint8_t snapedlines[MAXLINES+2*MAXSNAP][256][2];

int evblclk         = EVBLCLK_NTSC;
int vbl_clk         = VBLCLK;

struct resource app_data;
int frame           = 0;
uint8_t dbstick1,dbstick2;

int int_clk; 	/* counter for length of /INT pulses */
int master_clk;	/* Master clock */
int h_clk;   /* horizontal clock */
unsigned long clk_counter;
int last_line;
int mstate;
int key2vcnt        = 0;

int pendirq         = 0;
int enahirq         = 1;
int useforen        = 0;
long regionoff      = 0xffff;
int mxsnap          = 2;
int sproff          = 0;
int tweakedaudio    = 0;

uint8_t rom_table[8][4096];

uint8_t ram[64 + 256];
uint8_t extROM[1024];
uint8_t VDCwrite[256];
uint8_t ColorVector[MAXLINES];
uint8_t AudioVector[MAXLINES];
uint8_t *intRAM     = ram;
uint8_t *extRAM     = &ram[64];
uint8_t *rom        = NULL;
uint8_t *megarom    = NULL;

int key2[128];

static unsigned int key_map[6][8]= {
   {
      RETROK_0,
      RETROK_1,
      RETROK_2,
      RETROK_3,
      RETROK_4,
      RETROK_5,
      RETROK_6,
      RETROK_7
   },
	{
      RETROK_8,
      RETROK_9,
      RETROK_LALT/*YES key*/,
      RETROK_RALT/*NO key*/,
      RETROK_SPACE,
      RETROK_QUESTION,
      RETROK_l,
      RETROK_p
   },
   {
      RETROK_PLUS,
      RETROK_w,
      RETROK_e,
      RETROK_r,
      RETROK_t,
      RETROK_u,
      RETROK_i,
      RETROK_o
   },
   {
      RETROK_q,
      RETROK_s,
      RETROK_d,
      RETROK_f,
      RETROK_g,
      RETROK_h,
      RETROK_j,
      RETROK_k
   },
   {
      RETROK_a,
      RETROK_z,
      RETROK_x,
      RETROK_c,
      RETROK_v,
      RETROK_b,
      RETROK_m,
      RETROK_PERIOD
   },
   {
      RETROK_MINUS,
      RETROK_ASTERISK,
      RETROK_SLASH,
      RETROK_EQUALS,
      RETROK_y,
      RETROK_n,
      RETROK_DELETE,
      RETROK_RETURN
   }
};

static void setvideomode(int t)
{
   if (t)
   {
      evblclk = EVBLCLK_PAL;
      fps     = FPS_PAL;
   }
   else
   {
      evblclk = EVBLCLK_NTSC;
      fps     = FPS_NTSC;
   }
}

void handle_vbl(void)
{
	update_joy();
	update_audio();
	update_voice();
	draw_region();
	ext_IRQ();
	mstate = 1;
}

extern int RLOOP;

void handle_evbl(void)
{
   static int rest_cnt=0;
   int i       = (15*app_data.speed/100);
   rest_cnt    = (rest_cnt+1)%(i<5?5:i);
   last_line   =0;
   master_clk -= evblclk;
   frame++;

   /*
    * C7010/PAL: 313*456/18 = 7929 1/3 machine cycles per frame.  Match the
    * continuous beam phase with the same 7929/7930 integer schedule used by
    * O2EM-NG so the T1/VBL/VDC timebase does not accumulate fractional drift.
    */
   if (app_data.euro && C7010_IsActive())
      evblclk = C7010Pal_FrameCycles(frame);

   finish_display();

   if (app_data.crc == 0xA7344D1F)
   {
      for (i=0; i<140; i++)
      {
         ColorVector[i] = (VDCwrite[0xA3] & 0x7f) | (p1 & 0x80);
         AudioVector[i] = VDCwrite[0xAA];
      }      
   }/*Atlantis*/
   else
   {
      for (i=0; i<MAXLINES; i++)
      {
         ColorVector[i] = (VDCwrite[0xA3] & 0x7f) | (p1 & 0x80);
         AudioVector[i] = VDCwrite[0xAA];
      }
   }


   if (key2vcnt++ > 10)
   {
      key2vcnt   = 0;
      for (i=0; i<128; i++)
         key2[i] = 0;
      dbstick1   = 0;
      dbstick2   = 0;
   }
   if (app_data.limit)
      RLOOP=0;
   mstate=0;

}

void handle_evbll(void)
{
   static int rest_cnt=0;
   int i    = (15*app_data.speed/100);
   rest_cnt = (rest_cnt+1)%(i<5?5:i);

   /******************* 150 */

   for (i=150; i<MAXLINES; i++)
   {
      ColorVector[i] = (VDCwrite[0xA3] & 0x7f) | (p1 & 0x80);
      AudioVector[i] = VDCwrite[0xAA];
   }

   if (key2vcnt++ > 10)
   {
      key2vcnt   = 0;
      for (i=0; i<128; i++)
         key2[i] = 0;
      dbstick1   = 0;
      dbstick2   = 0;
   }

   if (app_data.limit)
      RLOOP      = 0;
   mstate        = 0;	
}

static void do_kludges(void)
{
   switch (app_data.crc)
   {
      case 0xA7344D1F: /* Atlantis */
         regionoff    = 0;
         pendirq      = 1;
         setvideomode(1);
         break;
      case 0x881CEAE4: /* Wall Street */
         mxsnap       = 3;
         pendirq      = 1;
         setvideomode(1);
         evblclk      = 6100;
         break;
      case 0x202F2749: /* Q*bert */
         regionoff    = 0;
         useforen     = 1;
         break;
      case 0x9E42E766: /* Turtles */
      case 0x1C750349: /* Turtles (Europe) */
         mxsnap       = 0;
         useforen     = 1;
         break;
      case 0x06861A9C: /* Flashpoint 5 (Videopac adaptation) */
         useforen     = 1;
         setvideomode(1);
         break;
      case 0xFB83171E: /* Blockout */
      case 0xD38153F6: /* Blockout (French) */
         enahirq      = 0;
         regionoff    = 1;
         pendirq      = 1;
         mxsnap       = 3;
         break;
      case 0x5216771A: /* Popeye */
         tweakedaudio = 1;
         regionoff    = 1;
         break;
      default:
         break;
   }

   if (app_data.crc == 0x0C2E4811) regionoff=11;			/* Out of this World! / Helicopter Rescue! */
   if (app_data.crc == 0x67069924) regionoff=11;			/* Smithereens! */
   if (app_data.crc == 0x44D1A8A5) regionoff=11;			/* Smithereens! (European version) */
   if (app_data.crc == 0x2391C2FB) regionoff=11;			/* Smithereens! + */
   if (app_data.crc == 0xBB4AD548) regionoff=11;			/* Smithereens! modified 1 */
   if (app_data.crc == 0x25057C11) regionoff=11;			/* Smithereens! modified 2 */
   if (app_data.crc == 0xB936BD78) regionoff=12;			/* Type & Tell */
   if (app_data.crc == 0xAD8B9AE0) regionoff=2;			/* Type & Tell modified 1 */
   if (app_data.crc == 0x5C02BEE6) regionoff=2;			/* Type & Tell modified 2 */
   if (app_data.crc == 0xDC30AD3D) regionoff=10;			/* Dynasty! */
   if (app_data.crc == 0x7810BAD5) regionoff=8;			/* Dynasty! (European) */
   if (app_data.crc == 0xD0BC4EE6) regionoff=12;			/* Frogger */
   if (app_data.crc == 0xA57D84F3) regionoff=8;			/* Frogger BR */
   if (app_data.crc == 0x825976A9) regionoff=0;			/* Mousing Cat 8kb */
   if (app_data.crc == 0xF390BFEC) regionoff=0;			/* Mousing Cat 4kb */
   if (app_data.crc == 0x61A350E6) regionoff=0;			/* Mousing Cat (french) */
   if (app_data.crc == 0x3BFEF56B) regionoff=1;			/* Four in 1 Row! */
   if (app_data.crc == 0x7C747245) regionoff=1;			/* Four in 1 Row! modified */
   if (app_data.crc == 0x9B5E9356) regionoff=1;			/* Four in 1 Row! (french) */

   if (app_data.crc == 0x6CEBAB74) regionoff=12;			/* P.T. Barnum's Acrobats! (European version) */
   if (app_data.crc == 0xE7B26A56) regionoff=12;			/* P.T. Barnum's Acrobats! (European version - Extra keys) */

   if (app_data.crc == 0xA57E1724) mxsnap=12;				/* Catch the Ball / Noughts and Crosses */
   if (app_data.crc == 0xBE4FF48E) mxsnap=12;				/* Catch the Ball / Noughts and Crosses modified */
   if (app_data.crc == 0xFD179F6D) mxsnap=3;				/* Clay Pigeon! */
   if (app_data.crc == 0x9C9DDDF9) mxsnap=3;				/* Verkehr */
   if (app_data.crc == 0x95936B07) mxsnap=3;				/* Super Cobra */
   if (app_data.crc == 0xD0BC4EE6) mxsnap=3;				/* Frogger */
   if (app_data.crc == 0xA57D84F3) mxsnap=3;				/* Frogger BR */
   if (app_data.crc == 0x3BFEF56B) mxsnap=6;				/* Four in 1 Row! */
   if (app_data.crc == 0x9B5E9356) mxsnap=6;				/* Four in 1 Row! (french) */
   if (app_data.crc == 0x7C747245) mxsnap=6;				/* Four in 1 Row! modified */	

   if (app_data.crc == 0x39E31BF0) setvideomode(1);		/* Jake */
   if (app_data.crc == 0x92D0177B) setvideomode(1);		/* Jake (hack) */
   if (app_data.crc == 0x3351FEDA) setvideomode(1);		/* Power Lords */
   if (app_data.crc == 0x40AE062D) setvideomode(1);		/* Power Lords (alternate) */
   if (app_data.crc == 0xD158EEBA) setvideomode(1);		/* Labirinth */
   if (app_data.crc == 0x26B0FF5B) setvideomode(1);		/* Nightmare */	
   if (app_data.crc == 0xDF36683F) setvideomode(1);		/* Shark Hunter */	
   if (app_data.crc == 0xAF307559) setvideomode(1);		/* Super Bee 8Kb */	
   if (app_data.crc == 0x9585D511) setvideomode(1);		/* Super Bee 4Kb */	
   if (app_data.crc == 0x58FA6766) setvideomode(1);		/* War of the Nerves */	
   if (app_data.crc == 0x58FA6766) setvideomode(1);		/* War of the Nerves */	
   if (app_data.crc == 0x39989464) setvideomode(1);		/* Hockey! / Soccer! */	
   if (app_data.crc == 0x3BFEF56B) setvideomode(1);		/* Four in 1 Row! */
   if (app_data.crc == 0x9B5E9356) setvideomode(1);		/* Four in 1 Row! (french) */
   if (app_data.crc == 0x7C747245) setvideomode(1);		/* Four in 1 Row! modified */
   if (app_data.crc == 0x68560DC7) setvideomode(1);		/* Jopac Moto Crash */
   if (app_data.crc == 0x020FCA15) setvideomode(1);		/* Jopac Moto Crash modified (non VP+) */
   if (app_data.crc == 0xC4134DF8) setvideomode(1);		/* Helicopter Rescue + */
   if (app_data.crc == 0x0D2D721D) setvideomode(1);		/* Trans American Rally + */
   if (app_data.crc == 0x9D72D4E9) setvideomode(1);		/* Blobbers */
   if (app_data.crc == 0xB2F0F0B4) setvideomode(1);		/* Le Tresor Englouti + */
   if (app_data.crc == 0x0B2DEB61) setvideomode(1);		/* Tutankham */
   if (app_data.crc == 0x313547EB) setvideomode(1);		/* VP53 */ 
   if (app_data.crc == 0xA57E1724) setvideomode(0);		/* Catch the Ball / Noughts and Crosses */
   if (app_data.crc == 0xBE4FF48E) setvideomode(0);		/* Catch the Ball / Noughts and Crosses modified */
   if (app_data.crc == 0xFB83171E) setvideomode(0);		/* Blockout*/
   if (app_data.crc == 0xD38153F6) setvideomode(0);		/* Blockout (french) */
   if (app_data.crc == 0x9BFC3E01) setvideomode(0);		/* Demon Attack */	
   if (app_data.crc == 0x50AF9D45) setvideomode(0);		/* Demon Attack + */	
   if (app_data.crc == 0x9884EF36) setvideomode(0);		/* Demon Attack + modified */	
   if (app_data.crc == 0x4A578DFE) setvideomode(0);		/* Restaurant ntsc */
   if (app_data.crc == 0x863D5E2D) setvideomode(0);		/* Shark Hunter ntsc */

   if (app_data.crc == 0xD62814A3) evblclk=12000;			/* Pick Axe Pete */
   if (app_data.crc == 0xB2FFB353) evblclk=12000;			/* Pick Axe Pete + */
   if (app_data.crc == 0x81C20196) evblclk=12000;			/* Pick Axe Pete + (modified) */

   if ((app_data.crc == 0xF390BFEC) || (app_data.crc == 0x825976A9) || (app_data.crc ==  0x61A350E6)){	/* Mousing Cat */
      setvideomode(1);
      evblclk=7642;
   }

   if (app_data.crc == 0xD0BC4EE6) {					    /* Frogger */
      setvideomode(1);
      evblclk=7642;

   } 
   if (app_data.crc == 0x26517E77) {						/* Commando Noturno */
      setvideomode(1);
      evblclk=6100;
      regionoff=12;
   }
   if (app_data.crc == 0xA57E1724) {						/* Catch the ball*/
      regionoff=5;
      sproff=1;

   }

   if ((app_data.crc == 0x2DCB77F0) || (app_data.crc == 0xF6882734)) {	/* Depth Charge / Marksman */
      setvideomode(1);
      evblclk=8000;
   }
   if (app_data.crc == 0xD0BC4EE6) tweakedaudio=1;			/* Frogger */
   if (app_data.crc == 0xA57D84F3) tweakedaudio=1;			/* Frogger BR */
   if (app_data.crc == 0xAFB23F89) tweakedaudio=1;			/* Musician */
   if (app_data.crc == 0xC4134DF8) tweakedaudio=1;			/* Helicopter Rescue + */
   if (app_data.crc == 0x0D2D721D) tweakedaudio=1;			/* Trans American Rally + */

   if (app_data.crc == 0xD3B09FEC) sproff=1;				/* Volleyball! */		
   if (app_data.crc == 0x551E38A2) sproff=1;				/* Volleyball! (french) */	

}



int init_system(void)
{
   int i,j,k;

   last_line      = 0;
   dbstick1       = 0x00;
   dbstick2       = 0x00;
   mstate         = 0;
   int_clk        = 0;
   frame          = 0;
   x_latch        = 0;
   y_latch        = 0;
   key2vcnt       = 0;
   master_clk     = 0;
   h_clk          = 0;
   line_count     = 0;
   itimer         = 0;
   clk_counter    = 0;
   C7010_BeamReset();
   init_roms();
   for(i=0; i<256; i++)
   {
      VDCwrite[i] = 0;
      extRAM[i]   = 0;
   }
   for(i=0; i<64; i++)
      intRAM[i]   = 0;

   for (i=0; i < MAXLINES; i++)
      AudioVector[i] = ColorVector[i] = 0;

   for (i=0; i<MAXLINES+2*MAXSNAP; i++)
      for (j=0; j<256; j++)
         for (k=0; k<2; k++)
            snapedlines[i][j][k]=0;

   for (i=0; i<256*2; i++)
      key[i]  = 0;
   for (i=0; i<128; i++)
      key2[i] = 0;

   key2vcnt   = 0;
   /* the C7010 override below must not outlive its content */
   vbl_clk    = VBLCLK;
   if (app_data.euro)
      setvideomode(1);
   else
      setvideomode(0);

   /* C7010: reference PAL vertical timing (O2EM-NG: VBL 6151, frame 7929). */
   if (app_data.euro && C7010_IsActive())
   {
      evblclk = EVBLCLK_PAL_C7010;
      vbl_clk = VBLCLK_PAL_C7010;
   }

   do_kludges();
   if (!init_vpp())
      return 0;
   clear_collision();
   return 1;
}

void init_roms(void)
{
   rom      = rom_table[0];
   romlatch = 0;
}

uint8_t read_t1(void)
{
   /*17*/
   if ((h_clk > 16) || (master_clk > vbl_clk))
      return 1;
   return 0;
}


void write_p1(uint8_t d)
{
   C7010_WriteP1(d);

   if ((d & 0x80) != (p1 & 0x80))
   {
      int i;
      int l = snapline((int)((float)master_clk/22.0+0.1), VDCwrite[0xA3], 1);
      for (i=l; i<MAXLINES; i++)
         ColorVector[i] = (VDCwrite[0xA3] & 0x7f) | (d & 0x80);
   }
   p1 = d;
   if (app_data.bank == 2)
      rom = rom_table[~p1 & 0x01];
   else if (app_data.bank == 3)
      rom = rom_table[~p1 & 0x03];
   else if (app_data.bank == 4)
      rom = rom_table[(p1 & 1)?0:romlatch];
}

uint8_t read_P2(void)
{
   if (NeedsPoll)
      poll_keyboard();

   if (!(p1 & 0x04))
   {
      int si = (p2 & 7);
      int so = 0xff;

      if (si<6)
      {
         int i;

         for (i=0; i<8; i++)
         {
            int km = key_map[si][i];
            //FIXME
            if (km > 127 && key[km])
                so = i ^ 0x07;
            else if ( key[km] && (!joykeystab[km]))
                so = i ^ 0x07;
         }
      }
      if (so != 0xff)
      {
         p2 = p2 & 0x0F;
         p2 = p2 | (so << 5);
      }
      else
         p2 = p2 | 0xF0;
   }
   else
      p2 = p2 | 0xF0;

   return(p2);

}


uint8_t ext_read(uint16_t adr){
	uint8_t d;
	uint8_t si;
	uint8_t m;
	int i;

	{
		uint8_t c7010_value = 0;
		if (C7010_ExternalRead((uint8_t)adr, &c7010_value))
			return c7010_value;
	}

	if (!(p1 & 0x08) && !(p1 & 0x40)) {
		/* Handle VDC Read */
		/* registers A0-AF are mirrored at B0-BF (MAME i8244) */
		if ((adr & 0xE0) == 0xA0) adr &= ~0x10;
		switch(adr) {
			case 0xA1:
				d = VDCwrite[0xA0] & 0x02;
				if (master_clk > vbl_clk) d = d | 0x08;
				if (h_clk < (LINECNT-7)) d = d | 0x01;
				if (sound_IRQ) d = d | 0x04;
				sound_IRQ=0;
				return d;
			case 0xA2:
				si = VDCwrite[0xA2];
				m=0x01;
				d=0;
				for(i=0; i<8; i++) {
					if (si & m) {
						if (coltab[1] & m) d = d | (coltab[1] & (m ^ 0xFF));
						if (coltab[2] & m) d = d | (coltab[2] & (m ^ 0xFF));
						if (coltab[4] & m) d = d | (coltab[4] & (m ^ 0xFF));
						if (coltab[8] & m) d = d | (coltab[8] & (m ^ 0xFF));
						if (coltab[0x10] & m) d = d | (coltab[0x10] & (m ^ 0xFF));
						if (coltab[0x20] & m) d = d | (coltab[0x20] & (m ^ 0xFF));
						if (coltab[0x80] & m) d = d | (coltab[0x80] & (m ^ 0xFF));
					}
					m = m << 1;
				}
				clear_collision();
				return d;
			case 0xA5:
				if (!(VDCwrite[0xA0] & 0x02)) {
					return x_latch;
				}
				else {
					x_latch = h_clk * 12;
					return x_latch;
				}			
			case 0xA4:
				if (!(VDCwrite[0xA0] & 0x02)) {
					return y_latch;
				}
				else {
					y_latch = master_clk/22;
					if (y_latch > 241) y_latch=0xFF;
					return y_latch;
				}
			case 0x02:
			case 0x06:
			case 0x0A:
			case 0x0E:
			case 0xA3:
			case 0xA7:
			case 0xA8:
			case 0xA9:
				/* write-only registers: minor system color, VDC color
				 * and sound shift registers read as 0 (MAME i8244) */
				return 0;
			default:
				/* object registers are not accessible while the
				 * display is enabled, grid registers while the grid
				 * is enabled (MAME i8244) */
				if ((adr < 0x80) && (VDCwrite[0xA0] & 0x20)) return 0;
				if ((adr >= 0xC0) && (VDCwrite[0xA0] & 0x08)) return 0;
				return VDCwrite[adr];
		}
		} else if (!(p1 & 0x10)) {
		/* Handle ext RAM Read */
		if (app_data.megaxrom && (adr >= 0x80)) {
			/* MegaCART registers are mirrored every 4 bytes */
			if ((adr & 0x83) == 0x83) {
				/* TODO: emulate EEPROM data in */
				return 0xff;
			} else return extRAM[adr & 0x83];
		} else return extRAM[adr & 0xFF];
 	} else if (!(p1 & 0x20)) {
		/* Read a Videopac+ register */
		return vpp_read(adr);
	} else if (app_data.exrom && (p1 & 0x02)) {
		/* Handle read from exrom */
		return extROM[(p2 << 8) | (adr & 0xFF)];
	} else if (app_data.megaxrom && !(p1 & 0x02) && !(p1 & 0x40)) {
		/* Handle data read from MegaCART */
		return megarom[(extRAM[0x81] << 12) | ((p2 & 0x0f) << 8) | (adr & 0xff)];
 	}

	return 0;
}


uint8_t in_bus(void)
{
   uint8_t si=0,d=0, jn=0;

   if ((p1 & 0x08) && (p1 & 0x10))
   {
      uint8_t mode = 0;

      /* Handle joystick read */
      if (!(p1 & 0x04))
         si       = (p2 & 7);
      d=0xFF;
      if (si == 1)
      {
         mode     = app_data.stick[0];
         jn       = 0;
      }
      else
      {
         mode     = app_data.stick[1];
         jn       = 1;
      }

      switch(mode)
      {
         case 1:
         case 2: 
            d     = keyjoy(jn);
            break;
      }
      if (si == 1)
      {
         if (dbstick1)
            d     = dbstick1;
      }
      else
      {
         if (dbstick2)
            d     = dbstick2;
      }
   }
   return d;
}


void ext_write(uint8_t dat, uint16_t adr)
{
   int i;


   if (C7010_ExternalWrite((uint8_t)adr, dat) && (p1 & 0x08))
      return;

   if (!(p1 & 0x08))
   {
      /* Handle VDC Write */		
      /* registers A0-AF are mirrored at B0-BF (MAME i8244) */
      if ((adr & 0xE0) == 0xA0)
         adr &= ~0x10;

      /* object registers are not accessible while the display is
       * enabled, grid registers while the grid is enabled; F0-FF
       * is unmapped (MAME i8244) */
      if ((adr < 0x80) && (VDCwrite[0xA0] & 0x20) && !C7010_IsActive())
         return;
      if (((adr >= 0xC0) && (VDCwrite[0xA0] & 0x08)) || (adr >= 0xF0))
         return;
      /* writes to read-only (A1/A4/A5) and unused registers are
       * dropped (MAME i8244) */
      if ((adr == 0xA1) || (adr == 0xA4) || (adr == 0xA5) || (adr == 0xA6)
            || ((adr < 0x10) && ((adr & 0x03) == 0x03))
            || ((adr >= 0xAB) && (adr <= 0xAF))
            || ((adr >= 0xC9) && (adr <= 0xCF))
            || ((adr >= 0xD9) && (adr <= 0xDF))
            || ((adr >= 0xEA) && (adr <= 0xEF)))
         return;
      /* bits not connected on real hardware (MAME i8244): major
       * system color registers d4-d7 and Y CAM d0, horizontal grid
       * high byte d1-d7 */
      if ((adr >= 0x10) && (adr < 0x80))
      {
         if ((adr & 0x03) == 0x03)
            dat &= 0x0F;
         else if ((adr & 0x03) == 0x00)
            dat &= 0xFE;
      }
      else if ((adr & 0xF0) == 0xD0)
         dat &= 0x01;
      if (adr == 0xA0)
      {
         if ((VDCwrite[0xA0] & 0x02) && !(dat & 0x02))
         {
            y_latch = master_clk/22;
            x_latch = h_clk * 12;
            if (y_latch > 241) y_latch=0xFF;
         }
         /* C7010 keeps drawing rows after VBL; allow the renderer to
          * follow the cartridge for the whole frame. */
         if ((C7010_IsActive() || master_clk <= vbl_clk) && (VDCwrite[0xA0] != dat))
            draw_region();
      }
      else if (adr == 0xA3)
      {
         int l = snapline((int)((float)master_clk/22.0+0.5), dat, 1);
         for (i=l; i<MAXLINES; i++)
            ColorVector[i] = (dat & 0x7f) | (p1 & 0x80);
      }
      else if (adr == 0xAA)
      {
         /* bit 6 of the sound control register is not connected
          * on real hardware (MAME i8244) */
         dat &= 0xBF;
         for (i=master_clk/22; i<MAXLINES; i++) AudioVector[i]=dat;
      }
      else if ((adr >= 0x40) && (adr <= 0x7f) && ((adr & 2) == 0))
      {
         /* simulate quad: all 4 sub quad position registers
          * are mapped to the same internal register */
         adr = adr & 0x71;
         /* Another minor thing: the y register always returns
          * bit 0 as 0 */
         if ((adr & 1) == 0) dat = dat & 0xfe;
         VDCwrite[adr] = VDCwrite[adr+4] = VDCwrite[adr+8] = VDCwrite[adr+12] = dat;
      }
      VDCwrite[adr]=dat;
   }
   else if (!(p1 & 0x10) && !(p1 & 0x40))
   {
      adr = adr & 0xFF;

      /* Handle ext RAM Write */
      if (adr < 0x80)
         extRAM[adr] = dat;
      else
      {
         if (app_data.bank == 4)
         {
            romlatch = (~dat) & 7;
            rom=rom_table[(p1 & 1)?0:romlatch];
         }

         /* Handle The Voice */
         if (!(dat & 0x20))
            reset_voice();
         else
         {
            if (adr == 0xE4)
               set_voice_bank(0);
            else if ((adr >= 0xE8) && (adr <= 0xEF))
               set_voice_bank(adr-0xE7);
            else if (((adr >= 0x80) && (adr <= 0xDF)) || ((adr >= 0xF0) && (adr <= 0xFF)))
               trigger_voice(adr);
         }
      }
   }
   else if (!(p1 & 0x20)) /* Write to a Videopac+ register */
      vpp_write(dat,adr);
}

int snapline(int pos, uint8_t reg, int t)
{
	int i;
	/* highest index touched below is pos+MAXSNAP+(mxsnap-1) for the
	 * probe loop and pos+MAXSNAP for the store; the old guard only
	 * checked pos itself and overflowed snapedlines for lines past
	 * ~549, reachable with large evblclk kludges (Pick Axe Pete) */
	if (pos+MAXSNAP+mxsnap < MAXLINES+MAXSNAP+MAXSNAP)
   {
		for (i=0; i<mxsnap; i++)
      {
			if (snapedlines[pos+MAXSNAP-i][reg][t]) return pos-i;
			if (snapedlines[pos+MAXSNAP+i][reg][t]) return pos+i;
		}
		snapedlines[pos+MAXSNAP][reg][t]=1;
	}
	return pos;
}

static size_t savestate_legacy_size(void)
{
   return sizeof(app_data.crc) +
      sizeof(app_data.bios) +
      256 +
      256 +
      64 +
      sizeof(pc) +
      sizeof(sp) +
      sizeof(bs) +
      sizeof(p1) +
      sizeof(p2) +
      sizeof(ac) +
      sizeof(cy) +
      sizeof(f0) +
      sizeof(A11) +
      sizeof(A11ff) +
      sizeof(timer_on) +
      sizeof(count_on) +
      sizeof(reg_pnt) +
      sizeof(tirq_en) +
      sizeof(xirq_en) +
      sizeof(irq_ex) +
      sizeof(xirq_pend) +
      sizeof(tirq_pend);
}

/* Fixed part of the extended "O2S2"/"O2S3" block, including magic. */
#define SAVESTATE_EXT_SIZE (4 + 4 + 8 * 4 + 4 + 4 + 5 + 3 * 4 + 2 * MAXLINES)

size_t savestate_size(void)
{
   return savestate_legacy_size() +
      /* extended state block (magic "O2S2") */
      4 +                    /* magic */
      4 +                    /* acc, itimer, t_flag, f1 */
      8 * 4 +                /* clk, master_count, master_clk, h_clk,
                                int_clk, mstate, last_line, frame */
      4 +                    /* romlatch */
      4 +                    /* clk_counter */
      5 +                    /* line_count, x_latch, y_latch, dbstick1/2 */
      3 * 4 +                /* sound_IRQ, snd_shift_count, snd_period_acc */
      MAXLINES +             /* ColorVector */
      MAXLINES +             /* AudioVector */
      vpp_state_size() +
      (C7010_IsActive() ? C7010_StateSize() : 0); /* "C7S1" block */
}

#define ST_S_U8(v)  { data[offset++] = (uint8_t)(v); }
#define ST_S_I32(v) { int32_t tmp_ = (int32_t)(v); memcpy(data+offset, &tmp_, 4); offset += 4; }
#define ST_L_U8(v)  { (v) = data[offset++]; }
#define ST_L_I32(v) { int32_t tmp_; memcpy(&tmp_, data+offset, 4); (v) = tmp_; offset += 4; }

/*
 * Locate the optional C7010 block without touching emulation state.
 * Returns false only for a truncated/corrupt container. The block itself is
 * validated separately with C7010_StateValidate().
 */
static bool savestate_find_c7010(const uint8_t *data, size_t size,
                                 size_t *c7010_offset, bool *present)
{
   size_t pos = savestate_legacy_size();

   *c7010_offset = 0;
   *present = false;

   if (size < pos)
      return false;
   if (size - pos < 4)
      return true;

   if (data[pos] != 'O' || data[pos + 1] != '2' || data[pos + 2] != 'S')
      return true;
   if (data[pos + 3] == '2')
      return true; /* old extended block: no C7010 */
   if (data[pos + 3] != '3')
      return false;

   pos += SAVESTATE_EXT_SIZE;
   if (pos > size || size - pos < vpp_state_size())
      return false;
   pos += vpp_state_size();

   if (size - pos < 4)
      return true;
   if (data[pos] == 'C' && data[pos + 1] == '7' &&
       data[pos + 2] == 'S' && data[pos + 3] == '1')
   {
      if (size - pos < C7010_StateSize())
         return false;
      *c7010_offset = pos;
      *present = true;
   }
   return true;
}

bool savestate_to_mem(uint8_t *data, size_t size)
{
   int offset = 0;

   if (size < savestate_size())
      return false;

   memcpy(data+offset, &app_data.crc, sizeof(app_data.crc));
   offset += sizeof(app_data.crc);
   memcpy(data+offset, &app_data.bios, sizeof(app_data.bios));
   offset += sizeof(app_data.bios);
   memcpy(data+offset, VDCwrite, 256);
   offset += 256;
   memcpy(data+offset, extRAM, 256);
   offset += 256;
   memcpy(data+offset, intRAM, 64);
   offset += 64;
   memcpy(data+offset, &pc, sizeof(pc));
   offset += sizeof(pc);
   memcpy(data+offset, &sp, sizeof(sp));
   offset += sizeof(sp);
   memcpy(data+offset, &bs, sizeof(bs));
   offset += sizeof(bs);
   memcpy(data+offset, &p1, sizeof(p1));
   offset += sizeof(p1);
   memcpy(data+offset, &p2, sizeof(p2));
   offset += sizeof(p2);
   memcpy(data+offset, &ac, sizeof(ac));
   offset += sizeof(ac);
   memcpy(data+offset, &cy, sizeof(cy));
   offset += sizeof(cy);
   memcpy(data+offset, &f0, sizeof(f0));
   offset += sizeof(f0);
   memcpy(data+offset, &A11, sizeof(A11));
   offset += sizeof(A11);
   memcpy(data+offset, &A11ff, sizeof(A11ff));
   offset += sizeof(A11ff);
   memcpy(data+offset, &timer_on, sizeof(timer_on));
   offset += sizeof(timer_on);
   memcpy(data+offset, &count_on, sizeof(count_on));
   offset += sizeof(count_on);
   memcpy(data+offset, &reg_pnt, sizeof(reg_pnt));
   offset += sizeof(reg_pnt);
   memcpy(data+offset, &tirq_en, sizeof(tirq_en));
   offset += sizeof(tirq_en);
   memcpy(data+offset, &xirq_en, sizeof(xirq_en));
   offset += sizeof(xirq_en);
   memcpy(data+offset, &irq_ex, sizeof(irq_ex));
   offset += sizeof(irq_ex);
   memcpy(data+offset, &xirq_pend, sizeof(xirq_pend));
   offset += sizeof(xirq_pend);
   memcpy(data+offset, &tirq_pend, sizeof(tirq_pend));
   offset += sizeof(tirq_pend);

   /* extended state block */
   data[offset++] = 'O'; data[offset++] = '2';
   data[offset++] = 'S'; data[offset++] = '3';
   ST_S_U8(acc); ST_S_U8(itimer); ST_S_U8(t_flag); ST_S_U8(f1);
   ST_S_I32(clk); ST_S_I32(master_count);
   ST_S_I32(master_clk); ST_S_I32(h_clk); ST_S_I32(int_clk);
   ST_S_I32(mstate); ST_S_I32(last_line); ST_S_I32(frame);
   ST_S_I32(romlatch);
   ST_S_I32(clk_counter);
   ST_S_U8(line_count); ST_S_U8(x_latch); ST_S_U8(y_latch);
   ST_S_U8(dbstick1); ST_S_U8(dbstick2);
   ST_S_I32(sound_IRQ); ST_S_I32(snd_shift_count);
   ST_S_I32(snd_period_acc);
   memcpy(data+offset, ColorVector, MAXLINES); offset += MAXLINES;
   memcpy(data+offset, AudioVector, MAXLINES); offset += MAXLINES;
   offset += vpp_state_save(data+offset);
   if (C7010_IsActive())
   {
      if (!C7010_StateSave(data+offset, C7010_StateSize()))
         return false;
      offset += C7010_StateSize();
   }

   return true;
}

bool loadstate_from_mem(const uint8_t *data, size_t size)
{
   int offset        = 0;
   int bios          = app_data.bios;
   unsigned long crc = app_data.crc;
   size_t c7010_offset = 0;
   bool has_c7010 = false;

   if (size < savestate_legacy_size())
      return false;

   if (!savestate_find_c7010(data, size, &c7010_offset, &has_c7010))
      return false;
   if (C7010_IsActive() && !has_c7010)
      return false;
   if (has_c7010 &&
       !C7010_StateValidate(data + c7010_offset, C7010_StateSize()))
      return false;

   memcpy(&app_data.crc, data+offset, sizeof(app_data.crc));
   offset += sizeof(app_data.crc);

   if (app_data.crc != crc)
   {
      /* Wrong cart */
      app_data.crc = crc;
      return false;
   }

   memcpy(&app_data.bios, data+offset, sizeof(app_data.bios));
   offset += sizeof(app_data.bios);

   if (app_data.bios != bios)
   {
      /* Wrong bios */
      app_data.bios = bios;
      return false;
   }

   memcpy(VDCwrite, data+offset, 256);
   offset += 256;
   memcpy(extRAM, data+offset, 256);
   offset += 256;
   memcpy(intRAM, data+offset, 64);
   offset += 64;
   memcpy(&pc, data+offset, sizeof(pc));
   offset += sizeof(pc);
   memcpy(&sp, data+offset, sizeof(sp));
   offset += sizeof(sp);
   memcpy(&bs, data+offset, sizeof(bs));
   offset += sizeof(bs);
   memcpy(&p1, data+offset, sizeof(p1));
   offset += sizeof(p1);
   memcpy(&p2, data+offset, sizeof(p2));
   offset += sizeof(p2);
   memcpy(&ac, data+offset, sizeof(ac));
   offset += sizeof(ac);
   memcpy(&cy, data+offset, sizeof(cy));
   offset += sizeof(cy);
   memcpy(&f0, data+offset, sizeof(f0));
   offset += sizeof(f0);
   memcpy(&A11, data+offset, sizeof(A11));
   offset += sizeof(A11);
   memcpy(&A11ff, data+offset, sizeof(A11ff));
   offset += sizeof(A11ff);
   memcpy(&timer_on, data+offset, sizeof(timer_on));
   offset += sizeof(timer_on);
   memcpy(&count_on, data+offset, sizeof(count_on));
   offset += sizeof(count_on);
   memcpy(&reg_pnt, data+offset, sizeof(reg_pnt));
   offset += sizeof(reg_pnt);
   memcpy(&tirq_en, data+offset, sizeof(tirq_en));
   offset += sizeof(tirq_en);
   memcpy(&xirq_en, data+offset, sizeof(xirq_en));
   offset += sizeof(xirq_en);
   memcpy(&irq_ex, data+offset, sizeof(irq_ex));
   offset += sizeof(irq_ex);
   memcpy(&xirq_pend, data+offset, sizeof(xirq_pend));
   offset += sizeof(xirq_pend);
   memcpy(&tirq_pend, data+offset, sizeof(tirq_pend));
   offset += sizeof(tirq_pend);

   /* extended state block: absent in legacy states, which end here */
   if ((size > (size_t)(offset + 4))
         && (data[offset]   == 'O') && (data[offset+1] == '2')
         && (data[offset+2] == 'S')
         && ((data[offset+3] == '2') || (data[offset+3] == '3')))
   {
      int have_acc = (data[offset+3] == '3');
      offset += 4;
      ST_L_U8(acc); ST_L_U8(itimer); ST_L_U8(t_flag); ST_L_U8(f1);
      ST_L_I32(clk); ST_L_I32(master_count);
      ST_L_I32(master_clk); ST_L_I32(h_clk); ST_L_I32(int_clk);
      ST_L_I32(mstate); ST_L_I32(last_line); ST_L_I32(frame);
      ST_L_I32(romlatch);
      ST_L_I32(clk_counter);
      ST_L_U8(line_count); ST_L_U8(x_latch); ST_L_U8(y_latch);
      ST_L_U8(dbstick1); ST_L_U8(dbstick2);
      ST_L_I32(sound_IRQ); ST_L_I32(snd_shift_count);
      if (have_acc)
      {
         ST_L_I32(snd_period_acc);
      }
      else
         snd_period_acc = 0;
      memcpy(ColorVector, data+offset, MAXLINES); offset += MAXLINES;
      memcpy(AudioVector, data+offset, MAXLINES); offset += MAXLINES;
      offset += vpp_state_load(data+offset);
   }

   /* re-derive the bank pointer from the restored p1/romlatch; this
    * was previously never done, so bank-switched games resumed with a
    * stale mapping regardless of format */
   if (app_data.bank == 2)
      rom = rom_table[~p1 & 0x01];
   else if (app_data.bank == 3)
      rom = rom_table[~p1 & 0x03];
   else if (app_data.bank == 4)
      rom = rom_table[(p1 & 1) ? 0 : romlatch];

   if (has_c7010)
   {
      if (!C7010_StateLoad(data + c7010_offset, C7010_StateSize()))
         return false;
   }

   return true;
}
