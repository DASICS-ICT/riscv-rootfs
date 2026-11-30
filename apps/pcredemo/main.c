/* Derived from the PCRE pcredemo by Philip Hazel; see PROVENANCE.md. */
#include "runtime.h"
#include "pcre.h"
#include <stdio.h>
#include <string.h>

static int info(pcre *re,int item,void *out)
{
    uintptr_t args[8]={(uintptr_t)re,0,(uintptr_t)item,(uintptr_t)out};
    int rc=(int)pc_call((uintptr_t)pcre_fullinfo,args);
    if(rc) pc_contract_failure(20);
    return rc;
}
static void names(pcre *re,const char *subject,size_t length,int saved)
{
    info(re,PCRE_INFO_NAMECOUNT,&pc_shared.name_count);
    info(re,PCRE_INFO_CAPTURECOUNT,&pc_shared.capture_count);
    int count=pc_shared.name_count,captures=pc_shared.capture_count;
    if(count<0 || captures<0 || captures>127 || count>captures) pc_contract_failure(21);
    if(!count) { puts("No named substrings"); return; }
    info(re,PCRE_INFO_NAMEENTRYSIZE,&pc_shared.name_size);
    info(re,PCRE_INFO_NAMETABLE,&pc_shared.names);
    int stride=pc_shared.name_size;
    const unsigned char *table=pc_shared.names;
    pc_validate_names(re,count,captures,stride,table);
    puts("Named substrings");
    for(int i=0;i<count;i++) {
        const unsigned char *entry=table+i*stride;
        unsigned n=((unsigned)entry[0]<<8)|entry[1];
        if(n>=(unsigned)saved) { printf("(%u) %s: <unavailable>\n",n,entry+2); continue; }
        int lo=pc_shared.ovector[2*n],hi=pc_shared.ovector[2*n+1];
        if(lo==-1 && hi==-1) printf("(%u) %s: <unset>\n",n,entry+2);
        else {
            if(lo<0 || hi<lo || (size_t)hi>length) pc_contract_failure(24);
            printf("(%u) %s: %.*s\n",n,entry+2,hi-lo,subject+lo);
        }
    }
}
int main(int argc,char **argv)
{
    int all=0,first=1;
    if(argc>1 && !strcmp(argv[1],"-g")) { all=1; first++; }
    if(argc-first!=2) { fprintf(stderr,"Usage: pcredemo [-g] regex subject -dasics\n"); return 2; }
    size_t plen=strnlen(argv[first],128),len=strnlen(argv[first+1],128);
    if(plen>=128 || len>=128) { fprintf(stderr,"PCREDEMO_ARGUMENT_ERROR input exceeds 127 bytes\n"); return 2; }
    char subject[128]; memcpy(subject,argv[first+1],len+1);
    memcpy(pc_shared.pattern,argv[first],plen+1);
    memcpy(pc_shared.subject,subject,len+1);
    pc_initialize();
    uintptr_t compile_args[8]={(uintptr_t)pc_shared.pattern,0,(uintptr_t)&pc_shared.error,
                               (uintptr_t)&pc_shared.error_offset,0};
    pcre *re=(pcre *)pc_call((uintptr_t)pcre_compile,compile_args);
    if(!re) {
        if(pc_allocation_failed()) { puts("PCREDEMO_RESOURCE_ERROR allocation failed"); return 3; }
        char message[512]; pc_copy_error(message,sizeof message,pc_shared.error);
        if(pc_shared.error_offset<0 || (size_t)pc_shared.error_offset>plen) pc_contract_failure(25);
        printf("PCRE compilation failed at offset %d: %s\n",pc_shared.error_offset,message);
        return 1;
    }
    if(!pc_allocation_size(re)) pc_contract_failure(26);
    info(re,PCRE_INFO_OPTIONS,&pc_shared.options);
    int utf8=(pc_shared.options & PCRE_UTF8)!=0;
    puts("PCRE compilation ok");
    int matched=0,offset=0,options=0;
    unsigned iterations=0;
    for(;;) {
        if(++iterations>2*128+2) pc_contract_failure(27);
        for(int i=0;i<PCREDEMO_OVECTOR;i++) pc_shared.ovector[i]=-1;
        uintptr_t args[8]={(uintptr_t)re,0,(uintptr_t)pc_shared.subject,len,(uintptr_t)offset,
                           (uintptr_t)options,(uintptr_t)pc_shared.ovector,PCREDEMO_OVECTOR};
        int rc=(int)pc_call((uintptr_t)pcre_exec,args);
        if(rc==PCRE_ERROR_NOMATCH) {
            if(options && (size_t)offset<len) {
                offset++;
                while(utf8 && (size_t)offset<len && ((unsigned char)subject[offset]&0xc0)==0x80) offset++;
                options=0; continue;
            }
            pc_free(re);
            if(matched) return 0;
            puts("No match"); return 1;
        }
        if(rc<0) { printf("Matching error %d\n",rc); pc_free(re); return 3; }
        if(rc>PCREDEMO_OVECTOR/3) pc_contract_failure(28);
        int saved=rc ? rc : PCREDEMO_OVECTOR/3;
        pc_validate_offsets(saved,offset,len);
        int lo=pc_shared.ovector[0],hi=pc_shared.ovector[1];
        printf("\nMatch succeeded%s at offset %d\n",matched ? " again" : "",lo);
        matched=1;
        if(!rc) puts("ovector only has room for 9 captured substrings");
        for(int i=0;i<saved;i++) {
            int begin=pc_shared.ovector[2*i],end=pc_shared.ovector[2*i+1];
            if(begin==-1) printf("%2d: <unset>\n",i);
            else printf("%2d: %.*s\n",i,end-begin,subject+begin);
        }
        names(re,subject,len,saved);
        if(!all || (lo==hi && (size_t)hi==len)) break;
        offset=hi;
        options=lo==hi ? PCRE_NOTEMPTY_ATSTART|PCRE_ANCHORED : 0;
    }
    pc_free(re);
    return 0;
}
