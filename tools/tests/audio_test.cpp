#include <stdio.h>
#include "audio.h"
int main(){
  static short A[100], B[100]; for(int i=0;i<100;i++){A[i]=1000; B[i]=-400;}
  PcmClip ca, cb; ca.data=A; ca.frames=100; cb.data=B; cb.frames=100; AudioSource a,b,loopy; a.SetClip(&ca); b.SetClip(&cb); audioRegister(&a); audioRegister(&b);
  a.Play(); b.Play(); short out[10]; audioMix(out,10);
  printf("suma de dos fuentes: %d (esperado 600)\n", out[0]);
  b.mute=true; a.Play(); b.Play(); audioMix(out,10); printf("con una silenciada: %d (esperado 1000), la silenciada avanza: pos=%u\n", out[0], b.pos);
  a.volume=0.5f; a.Play(); b.mute=false; b.Stop(); audioMix(out,10); printf("volumen 0.5: %d (esperado 500)\n", out[0]);
  static short big[10]; for(int i=0;i<10;i++) big[i]=30000; PcmClip cc; cc.data=big; cc.frames=10; AudioSource c,d; c.SetClip(&cc); d.SetClip(&cc); audioRegister(&c); audioRegister(&d); c.Play(); d.Play(); a.Stop();
  audioMix(out,1); printf("saturación: %d (esperado 32767)\n", out[0]);
  c.Stop(); d.Stop(); loopy.SetClip(&cc); loopy.loop=true; audioRegister(&loopy); loopy.Play(); short o2[25]; audioMix(o2,25);
  printf("loop: sigue sonando tras terminar el clip=%d (esperado 1), muestra 24=%d\n", loopy.isPlaying(), o2[24]);
  a.SetClip(&ca); a.Play(); AudioSource e; e.SetClip(&ca); e.Play(); printf("isPlaying antes de registrar: %d\n", e.isPlaying());
  a.Play(); audioMix(out,10); a.Stop(); printf("Stop: %d\n", a.isPlaying());
  AudioSource once; once.SetClip(&ca); audioRegister(&once); once.Play(); short o3[150]; audioMix(o3,150); printf("one-shot termina solo: playing=%d (esperado 0)\n", once.isPlaying());
}
