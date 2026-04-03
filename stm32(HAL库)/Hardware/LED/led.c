#include "led.h"

void Led_Flash(u16 time)
{
	  static int temp;
	  if  (0==time) LED=0;                               //µÕµÁ∆Ωµ„¡¡
	  else if(++temp==time)	LED=~LED,temp=0;
}
