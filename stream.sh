#!/bin/bash
# log to the boot partition you can read in Windows
exec >>/config/stream.log 2>&1
echo "stream.sh START $(date)"
echo "PWD=$(pwd)"
echo "ls config:"
ls -l /config

# launch our python; capture its output in config
/usr/bin/python3 /config/ht_relay.py >>/config/ht_relay.out 2>&1 &
echo "launched ht_relay.py"

# add to scripts/stream.sh under your logging lines (runs in background)
( /usr/bin/nc -ul -p 5555 > /config/ht_udp.log ) &
echo "UDP listener on 5555 started"


DVR_PATH=/dvr
PID=0
AP_MODE=0
DVR_RECORDING=0
LONG_PRESS_DURATION=3
AP_PRESS_START=0

CONFIG_FILE="/config/setup.txt"

if [[ -f "$CONFIG_FILE" ]]; then
    SCREEN_MODE=$(awk '/\[screen mode\]/{f=1} f==1 && /mode =/{print $3; exit}' "$CONFIG_FILE")
    REC_FPS=$(awk '/\[dvr recording\]/{f=1} f==1 && /fps =/{print $3; exit}' "$CONFIG_FILE")
    GPIO_LAYOUT=$(awk '/\[gpio\]/{f=1} f==1 && /gpio_layout =/{print $3; exit}' "$CONFIG_FILE")
    OSD=$(awk '/\[msposd\]/{f=1} f==1 && /osd =/{print $3; exit}' "$CONFIG_FILE")
else
    echo "File $CONFIG_FILE not found. Exiting."
    exit 1
fi

#Assign GPIO layout
case "$GPIO_LAYOUT" in
    Ruby|ruby)
        DVR_BUTTON=`gpiofind PIN_32`
	AP_BUTTON=`gpiofind PIN_38`
        ;;
    Runcam|runcam)
        DVR_BUTTON=`gpiofind PIN_32`
	AP_BUTTON=`gpiofind PIN_11`
	;;
    Bonnet|bonnet)
        DVR_BUTTON=`gpiofind PIN_22`
	AP_BUTTON=`gpiofind PIN_11`
	;;
    *)
        echo "Invalid GPIO layout specified in $CONFIG_FILE. Exiting."
        exit 1
        ;;
esac

start_ap_mode() {
    # Check if connection already exists
    if nmcli connection show | grep -q "Hostspot"; then
        echo "Hostspot connection exists. Starting it..."
        nmcli con up Hostspot
    else
        echo "Creating new Hostspot connection..."
        nmcli con add type wifi ifname wlan0 con-name Hostspot autoconnect no ssid "OpenIPC GS"
        nmcli con modify Hostspot 802-11-wireless.mode ap 802-11-wireless.band bg ipv4.method shared
        nmcli con modify Hostspot wifi-sec.key-mgmt wpa-psk
        nmcli con modify Hostspot wifi-sec.psk "openipcgs"
        nmcli con modify Hostspot ipv4.addresses 192.168.4.1/24
        echo "Starting Hostspot..."
        nmcli con up Hostspot
    fi

    AP_MODE=1
    echo "AP mode started. Connect to 'OpenIPC GS' network to access files." > /run/pixelpilot.msg
    return 0
}

stop_ap_mode() {
    echo "Stopping AP mode..."

    nmcli con down Hostspot

    AP_MODE=0
    echo "AP mode off." > /run/pixelpilot.msg
}


#Start PixelPilot
pixelpilot --osd --osd-custom-message --osd-config /config/scripts/osd.json --screen-mode $SCREEN_MODE --dvr-framerate $REC_FPS --dvr-fmp4 --dvr-sequenced-files --dvr-template $DVR_PATH/record_%Y-%m-%d_%H-%M-%S.mp4 &
PID=$!

#Start MSPOSD on gs-side
if [[ "$OSD" == "ground" ]]; then
    msposd_rockchip --osd --ahi 0 --matrix 11 -v -r 5 --master 0.0.0.0:14551 &
fi

# Keep the script running
while true; do
	DVR_BUTTON_STATE=$(gpioget $DVR_BUTTON)
	AP_BUTTON_STATE=$(gpioget $AP_BUTTON)

	if [ "$AP_BUTTON_STATE" -eq 1 ]; then
            if [ "$AP_PRESS_START" -eq 0 ]; then
                AP_PRESS_START=$(date +%s)
            else
                current_time=$(date +%s)
                elapsed=$((current_time - AP_PRESS_START))
                if [ "$elapsed" -ge "$LONG_PRESS_DURATION" ]; then
                    if [ "$AP_MODE" -eq 0 ]; then
                        start_ap_mode
                    else
                        stop_ap_mode
                    fi
                    AP_PRESS_START=0
                    sleep 1
                fi
            fi
        fi

	if [ "$DVR_BUTTON_STATE" -eq 1 ]; then
		if [ "$DVR_RECORDING" -eq 0 ]; then
			echo "toggle DVR for $PID"
			kill -SIGUSR1 $PID
			DVR_RECORDING=1
			sleep 1
		elif [ "$DVR_RECORDING" -eq 1 ];then
			echo "toggle DVR for $PID"
			kill -SIGUSR1 $PID
			DVR_RECORDING=0
			sleep 1
		fi
	fi
sleep 0.1
done

echo "stream.sh END $(date)"

