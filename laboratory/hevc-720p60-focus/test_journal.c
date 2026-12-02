#include <assert.h>
#include "journal.h"
int main(int argc,char **argv){
    assert(argc==2);const char *p=argv[1];remove(p);unsigned char s[PV_JOURNAL_N];
    assert(!pv_journal_load(p,s)&&s[0]==0);
    assert(!pv_journal_write(p,3,'B'));assert(!pv_journal_write(p,3,'D'));
    assert(!pv_journal_write(p,4,'B'));assert(!pv_journal_write(p,5,'B'));assert(!pv_journal_write(p,5,'S'));
    FILE *f=fopen(p,"a");assert(f);fputs("PVFOCUS 6 D",f);fclose(f);
    assert(!pv_journal_load(p,s)&&s[3]=='D'&&s[4]=='B'&&s[5]==0&&s[6]==0);
    assert(!pv_journal_write(p,4,'Q'));assert(!pv_journal_load(p,s)&&s[4]=='Q');
    assert(!pv_journal_write(p,4,'B'));assert(!pv_journal_write(p,4,'D'));assert(!pv_journal_load(p,s)&&s[4]=='D');
    assert(pv_journal_write(p,PV_JOURNAL_N,'D')<0);remove(p);return 0;
}
