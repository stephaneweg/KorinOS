# bench.sh : mesures des deux noyaux du Pi (tools/pi/kernel_compare.py --script tools/pi/bench.sh) : des
# boucles de process, de fork, de tubes et de fichiers ; « time » de bash (temps réel). Lancé dans /bt.
# (pas de seq sur la carte : boucles for (( )) de bash)
cd /bt
mkdir /tmp/w
TIMEFORMAT='%R s'
echo "=== 200 x /bin/true (lancement d'un programme)"
time for ((i = 1; i <= 200; i++)); do /bin/true; done
echo "=== 200 x ( : ) (fork de bash)"
time for ((i = 1; i <= 200; i++)); do ( : ); done
echo "=== 50 x cat | grep | wc (tubes)"
time for ((i = 1; i <= 50; i++)); do cat big.txt | grep a | wc -l > /dev/null; done
echo "=== 100 x cp, rm sur /tmp (ramfs)"
time for ((i = 1; i <= 100; i++)); do cp big.txt /tmp/w/b.txt; rm /tmp/w/b.txt; done
echo "=== 100 x cp, rm sur / (FAT32)"
time for ((i = 1; i <= 100; i++)); do cp lines.txt /bt/l2.txt; rm /bt/l2.txt; done
echo "=== forktest 500"
forktest 500
echo "=== boucle de calcul de bash (sans appel système)"
time { n=0; for ((i = 1; i <= 20000; i++)); do n=$((n + i)); done; }
echo "=== fin"
