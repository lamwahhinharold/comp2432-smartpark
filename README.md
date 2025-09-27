# COMP2432 Smart Parking Management System

A Smart Parking Management System for The Hong Kong Polytechnic University, implementing OS-level scheduling algorithms to manage parking and essential facilities efficiently.

## Compile the program

`gcc SPMS_G19.c -o SPMS_G19`

## Execute the program

`./SPMS_G19`

## Sample commands

- addParking -member_A 2025-05-16 10:00 3.0 battery cable;
- addReservation -member_B 2025-05-14 08:00 3.0 battery cable;
- addEvent -member_E 2025-05-16 14:00 2.0 locker umbrella valetpark;
- bookEssentials -member_C 2025-05-11 13:00 4.0 battery;
- importBatch -batch001.dat;
- printBookings -fcfs;
- printBookings -prio;
- printBookings -ALL;
- endProgram;
