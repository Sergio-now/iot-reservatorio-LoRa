#!/bin/sh
# Reset do concentrador LR1302-SPI (SX1302 + SX1250) via pinctrl (sem /sys/class/gpio)
PINCTRL=/usr/bin/pinctrl
SX1302_RESET_PIN=17     # fallback: 23
SX1302_POWER_EN_PIN=18
SX1261_RESET_PIN=5
reset() {
  echo "CoreCell reset via pinctrl: SX1302_RESET=GPIO$SX1302_RESET_PIN POWER_EN=GPIO$SX1302_POWER_EN_PIN SX1261_RESET=GPIO$SX1261_RESET_PIN"
  $PINCTRL set $SX1302_POWER_EN_PIN op dh; sleep 0.1
  $PINCTRL set $SX1302_RESET_PIN op dh; sleep 0.1
  $PINCTRL set $SX1302_RESET_PIN op dl; sleep 0.1
  $PINCTRL set $SX1261_RESET_PIN op dl; sleep 0.1
  $PINCTRL set $SX1261_RESET_PIN op dh; sleep 0.1
}
stop() { $PINCTRL set $SX1302_RESET_PIN op dl; }
case "$1" in
  start) reset ;;
  stop) stop ;;
  *) echo "Usage: $0 {start|stop}"; exit 1 ;;
esac
exit 0
