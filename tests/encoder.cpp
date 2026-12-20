#define main converter_main
#include "../Src/UVQConv.cpp"
#undef main
#include <assert.h>
int main(){
    FBlock b[1024]={};
    u16 cb[256][4];
    for(int i=0;i<1024;i++){
        b[i].Count=1;
        for(int t=0;t<4;t++) b[i].W[t]=(u16)(0x0400+i);
    }
    UVQ_TrainCodebook(b,1024,cb,0);
    int zeros=0;
    for(int j=0;j<256;j++) for(int t=0;t<4;t++) zeros+=cb[j][t]==0;
    printf("Black codebook words for 1024 green/blue blocks: %d / 1024\n",zeros);
    
    int black=0,used[256]={},n=0;
    long error=0;
    for(int k=0;k<1024;k++){
        int j=UVQ_NearestCode(b[k].W,cb,0);
        if(!used[j]++) n++;
        int a=b[k].W[0], c=cb[j][0];
        black+=c==0;
        error+=abs((a>>5)-(c>>5))+abs((a&31)-(c&31));
    }
    printf("Black blocks %d, codes used %d, total G6+B5 absolute error %ld\n",black,n,error);
    
    assert(!black && !zeros && error<3000);
    for(int w=0;w<65536;w++) assert(UVQ_Pack565((w>>11)<<3,((w>>5)&63)<<2,(w&31)<<3,0)==w);
    assert(UVQ_Pack565(0,0,0,1)!=0);
    for(int i=0;i<16;i++) for(int t=0;t<4;t++) if(i&(1<<t)) b[1008+i].W[t]=0;
    UVQ_TrainCodebook(b,1024,cb,1);
    for(int i=0;i<1024;i++){
        int j=UVQ_NearestCode(b[i].W,cb,1);
        for(int t=0;t<4;t++) assert((b[i].W[t]==0)==(cb[j][t]==0));
    }
    puts("Encoder checks passed");
}
