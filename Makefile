bloodbank: bloodbank.c
	gcc -std=c99 -Wall -Wextra -O2 bloodbank.c -o bloodbank
clean:
	rm -rf bloodbank data
