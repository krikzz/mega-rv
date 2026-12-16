// This file has been modified from Ken Silverman's original release
// Included by ENGINE.C so the port can initialize Build's private tables
// without linking the DOS VGA, interrupt, mouse or stereo drivers.
int build_init(void)
{
    int i;

    if (getkensmessagecrc(FP_OFF(kensmessage))!=0x56c764d4u) return -1;
    tablesloaded=0;
    vidoption=2;
    qsetmode=200;
    numpages=1;
    initengine();
    if (!paletteloaded || !tablesloaded) return -1;
    for(i=1;i<MAXPALOOKUPS;i++) palookup[i]=palookup[0];
    settransnormal();
    return setgamemode(2,288,192);
}

int setgamemode(char mode,long width,long height)
{
    static long horizon[2][4*MAXYDIM];
    int i;
    if (mode!=2 || width!=288 || height!=192) return -1;
    xdim=width; ydim=height; bytesperline=320;
    for(i=0;i<=ydim;i++) ylookup[i]=i*bytesperline;
    setvlinebpl(bytesperline);
    horizlookup=horizon[0]; horizlookup2=horizon[1]; horizycent=2*ydim;
    oxyaspect=oxdimen=oviewingrange=-1;
    visibility=parallaxvisibility=512;
    setview(0,0,xdim-1,ydim-1);
    return 0;
}

void build_set_frame(unsigned char *dst)
{
    screen=dst+4*320+16;
    frameplace=FP_OFF(screen);
}


void uninitengine(void)
{
    if (artfil>=0) kclose(artfil);
    artfil=artfilnum=-1;
    pic=NULL;
    screen=NULL;
    frameplace=0;
    setviewcnt=0;
    tablesloaded=paletteloaded=0;
    memset(palookup,0,sizeof palookup);
    memset(waloff,0,sizeof waloff);
}

// PCX scanlines must stop at the edge of the viewport, before stride padding.
int build_screencapture(FILE *out,const unsigned char *rgb)
{
    int x,y,n;
    unsigned char *p;
    if (!out || !rgb || !frameplace) return -1;
    pcxheader[8]=xdim-1; pcxheader[9]=(xdim-1)>>8;
    pcxheader[10]=ydim-1; pcxheader[11]=(ydim-1)>>8;
    pcxheader[12]=pcxheader[66]=xdim;
    pcxheader[13]=pcxheader[67]=xdim>>8;
    pcxheader[14]=ydim; pcxheader[15]=ydim>>8;
    if (fwrite(pcxheader,1,128,out)!=128) return -1;
    for (y=0;y<ydim;y++) {
        p=(unsigned char *)(frameplace+ylookup[y]);
        for (x=0;x<xdim;x+=n) {
            for (n=1;n<63 && x+n<xdim && p[x+n]==p[x];n++) {}
            if ((n>1 || p[x]>=192) && fputc(192+n,out)==EOF) return -1;
            if (fputc(p[x],out)==EOF) return -1;
        }
    }
    return fputc(12,out)!=EOF && fwrite(rgb,1,768,out)==768 ? 0 : -1;
}
