#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned char sixlut[64] = {
'@','A','B','C','D','E','F','G',
'H','I','J','K','L','M','N','O',
'P','Q','R','S','T','U','V','W',
'X','Y','Z','[','/',']','^','_',
' ','!','"','#','$','%','&','\'',
'(',')','*','+',',','-','.','/',
'0','1','2','3','4','5','6','7',
'8','9',':',';','<','=','>','?'
};

static char sixbit(unsigned c)
{
 return(sixlut[c & 0x3f]);
}

/* Read the three marked frames of one 18-bit word. Keep the two high
   bits of each frame in their historical display positions. */
static int readframe(unsigned *word)
{
    unsigned value = 0;
    for (unsigned i = 0; i < 3; ++i) {
        int c;
        while ((c = getchar()) != EOF && !(c & 0x80)) puts("{nul}");
        if (c == EOF) {
            if (!i && !ferror(stdin)) return 0;
            fputs("ckabstape: incomplete paper-tape word or input error\n", stderr);
            return -1;
        }
        value |= ((unsigned)c >> 6) << (27 - 3*i);
        value |= ((unsigned)c & 077) << (12 - 6*i);
    }
    *word = value;
    return 1;
}

static int required(unsigned *word)
{
    if (readframe(word) == 1) { *word &= 0777777; return 1; }
    fputs("ckabstape: incomplete absolute block\n", stderr);
    return 0;
}

static void disasm(unsigned int instr)
{
	char *idx;
	if(instr & 0010000) idx = ",X"; else idx = "  ";

	if((instr & 0700000) != 0700000)
	switch(instr & 0740000){
	 case(0000000):
	  printf("CAL%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0040000):
	  printf("DAC%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0100000):
	  printf("JMS%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0140000):
	  printf("DZM%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0200000):
	  printf("LAC%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0240000):
	  printf("XOR%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0300000):
	  printf("ADD%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0340000):
	  printf("TAD%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0400000):
	  printf("XCT%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0440000):
	  printf("ISZ%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0500000):
	  printf("AND%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0540000):
	  printf("SAD%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 case(0600000):
	  printf("JMP%c %04o%s ", (instr & 0020000)?'*':' ', instr &07777, idx);
	  break;
	 default:
	  printf("????         ");
	  break;
	}
/*
 */
	if((instr & 0700000) == 0700000)
	 switch(instr){
	 case(0700000):
	  printf("IOT        ");
	  break;
	 case(0700002):
	  printf("IOF        ");
	  break;
	 case(0700004):
	  printf("CLOF       ");
	  break;
	 case(0700042):
	  printf("ION        ");
	  break;

	 case(0700101):
	  printf("RSF (hsrdr)");
	  break;
	 case(0700102):
	  printf("RCF (hsrdr)");
	  break;
	 case(0700104):
	  printf("RSA (hsrdr)");
	  break;
	 case(0700112):
	  printf("RRB (hsrdr)");
	  break;
	 case(0700144):
	  printf("RSB (hsrdr)");
	  break;

	 case(0700201):
	  printf("PSF (hsptp)");
	  break;
	 case(0700202):
	  printf("PCF (hsptp)");
	  break;
	 case(0700204):
	  printf("PSA (hsptp)");
	  break;
	 case(0700244):
	  printf("PSB (hsptp)");
	  break;

	 case(0700301):
	  printf("KSF (ttykb)");
	  break;
	 case(0700312):
	  printf("KRB (ttyrd)");
	  break;
	 case(0700314):
	  printf("IORS       ");
	  break;
	 case(0700322):
	  printf("KRS (ttykb)");
	  break;

	 case(0700401):
	  printf("TSF (ttyout)");
	  break;
	 case(0700402):
	  printf("TCF (ttyout)");
	  break;
	 case(0700406):
	  printf("TLS (ttyout)");
	  break;


	 case(0703302):
	  printf("CAF         ");
	  break;

	 case(0707721):
	  printf("SBA         ");
	  break;
	 case(0707722):
	 case(0707762):
	  printf("DBA         ");
	  break;
	 case(0707724):
	 case(0707764):
	  printf("EBA         ");
	  break;

/*
 */
	 case(0720000):
	  printf("AAS         ");
	  break;
	 case(0723000):
	  printf("AAC         ");
	  break;
	 case(0725000):
	  printf("AXS         ");
	  break;
	 case(0736000):
	  printf("CLLR        ");
	  break;
	 case(0735000):
	  printf("CLX         ");
	  break;
	 case(0722000):
	  printf("PAL         ");
	  break;
	 case(0721000):
	  printf("PAX         ");
	  break;
	 case(0730000):
	  printf("PLA         ");
	  break;
	 case(0731000):
	  printf("PLX         ");
	  break;
	 case(0724000):
	  printf("PXA         ");
	  break;
	 case(0726000):
	  printf("PXL         ");
	  break;


/*
 * operate instructions
 */
	 case(0740000):
	  printf("NOP         ");
	  break;
	 case(0740001):		/* CMA compliment AC */
	  printf("CMA         ");
	  break;
	 case(0740002):
	  printf("CML         ");
	  break;
	 case(0740004):
	  printf("OAS         ");
	  break;
	 case(0740010):
	  printf("RAL         ");
	  break;
	 case(0740020):
	  printf("RAR         ");
	  break;
	 case(0740030):
	  printf("IAC         ");
	  break;
	 case(0740031):
	  printf("TCA         ");
	  break;
	 case(0740040):
	  printf("HLT         ");
	  break;
	 case(0740100):
	  printf("SMA         ");
	  break;
	 case(0740200):
	  printf("SZA         ");
	  break;
	 case(0740400):
	  printf("SNL         ");
	  break;
	 case(0741000):
	  printf("SKP         ");
	  break;
	 case(0741100):
	  printf("SPA         ");
	  break;
	 case(0741200):
	  printf("SNA         ");
	  break;
	 case(0741400):
	  printf("SZL         ");
	  break;
	 case(0742010):
	  printf("RTL         ");
	  break;
	 case(0742020):
	  printf("RTR         ");
	  break;
	 case(0742030):
	  printf("SWHA        ");
	  break;
	 case(0744000):
	  printf("CLL         ");
	  break;
	 case(0744002):
	  printf("STL         ");
	  break;
	 case(0744010):
	  printf("CCL         ");
	  break;
	 case(0744020):
	  printf("RCL         ");
	  break;
	 case(0750000):
	  printf("CLA         ");
	  break;
	 case(0750001):
	  printf("LAS         ");
	  break;
	 case(0750004):
	  printf("LAT         ");
	  break;
	 case(0750010):
	  printf("GLK         ");
	  break;
	 case(0760000):
	  printf("LAW         ");
	  break;
	 default:
	  printf("???         ");
	  break;
	}
}

static int listing(void)
{
    unsigned word, column = 0, blocks = 0, errors = 0;
    int rc;
    while ((rc = readframe(&word)) == 1) {
        printf("%010o %c %c %c ", word, sixbit(word >> 12), sixbit(word >> 6), sixbit(word));
        if (++column == 4) { putchar('\n'); column = 0; }
        if (word & 00010000000) break;
    }
    if (rc <= 0) return rc < 0;
    puts("\n loader end ----");
    for (;;) {
        unsigned address, count_word, checksum;
        rc = readframe(&address);
        if (!rc && !blocks) return 0;  /* standalone RIM bootstrap */
        if (rc != 1) { fputs("ckabstape: missing transfer address\n", stderr); return 1; }
        address &= 0777777;
        printf("ADR: %010o\n", address);
        if (address & 0400000) {
            printf("FRAMECOUNT == 0 START ADR == %06o\n", address);
            printf("TOTAL BLKS %u TOTAL ERRS %u\n", blocks, errors);
            return errors != 0;
        }
        if (!required(&count_word) || !required(&checksum)) return 1;
        unsigned count = (0u - count_word) & 0777777;
        printf("CNT: %010o (%u)\nCKS: %06o\n", count, count, checksum);
        checksum += address + count_word;
        for (unsigned i = 0; i < count; ++i) {
            if (!required(&word)) return 1;
            checksum += word;
            printf("%05o: %06o  ", address++, word);
            disasm(word);
            printf("   ; %c%c%c \n", sixbit(word >> 12), sixbit(word >> 6), sixbit(word));
        }
        if (checksum & 0777777) {
            printf("****BAD CKSUM**** %06o\n", checksum & 0777777);
            ++errors;
        }
        ++blocks;
    }
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc != 1) { fputs("usage: ckabstape < paper-tape\n", stderr); return 1; }
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1) { perror("stdin"); return 1; }
#endif
    int rc = listing();
    return fflush(stdout) || ferror(stdout) ? 1 : rc;
}
