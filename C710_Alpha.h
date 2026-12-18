#ifndef C710_ALPHA_H
#define C710_ALPHA_H
/* Integer straight-alpha RGB565. Source/destination share the same quantization. */
static unsigned short C710Blend565(unsigned short d,unsigned short s,unsigned a) {
    unsigned inv=255-a, r,g,b;
    if(!a)return d;
    if(a==255)return s;
    r=(((s>>11)*a+(d>>11)*inv+127)/255);
    g=((((s>>5)&63)*a+((d>>5)&63)*inv+127)/255);
    b=(((s&31)*a+(d&31)*inv+127)/255);
    return (unsigned short)((r<<11)|(g<<5)|b);
}
/* Four taps in premultiplied space, with 4-bit subpixel fractions. The weights
   sum to 256, each component accumulator is bounded by 63*255*256. */
static unsigned short C710Bilinear565(unsigned short d,const unsigned short s[4],const unsigned char a[4],unsigned fx,unsigned fy){
    unsigned weights[4],i,sa=0,r=0,g=0,b=0,k,inv;
    weights[0]=(16-fx)*(16-fy);weights[1]=fx*(16-fy);weights[2]=(16-fx)*fy;weights[3]=fx*fy;
    for(i=0;i<4;i++){k=weights[i]*a[i];sa+=k;r+=(s[i]>>11)*k;g+=((s[i]>>5)&63)*k;b+=(s[i]&31)*k;}
    if(!sa)return d;
    inv=65280-sa;
    r=(r+(d>>11)*inv+32640)/65280;g=(g+((d>>5)&63)*inv+32640)/65280;b=(b+(d&31)*inv+32640)/65280;
    return (unsigned short)((r<<11)|(g<<5)|b);
}
/* Center-aligned, clamped source coordinates, in 4-bit fractional pixels. */
static unsigned C710SampleCoord(int pos,int src,int dst){int n=((2*pos+1)*src*8)/dst-8;if(n<0)n=0;if(n>(src-1)*16)n=(src-1)*16;return (unsigned)n;}
#endif
