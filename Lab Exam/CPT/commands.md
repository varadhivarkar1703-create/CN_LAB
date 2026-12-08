# **For RIP**



On R1:

enable

configure terminal

router rip

version 2

no auto-summary

network 10.0.0.0

passive-interface gigabitEthernet 0/0

exit

end





On R2:

enable

configure terminal

router rip

version 2

no auto-summary

network 10.0.0.0

passive-interface gigabitEthernet 0/0

exit

end





On R3:

enable

configure terminal

router rip

version 2

no auto-summary

network 10.0.0.0

passive-interface gigabitEthernet 0/0

exit

end



show ip protocols

show ip route



# **For OSPF**



**Configure router interfaces**





We assign IP addresses to the router interfaces and enable them using no shutdown.

Router 1 (R1)

enable

configure terminal



interface gigabitEthernet 0/0

ip address 10.10.10.1 255.255.255.192

no shutdown

exit



interface gigabitEthernet 0/1

ip address 10.10.11.1 255.255.255.252

no shutdown

exit



end

write memory





Router 2 (R2)

enable

configure terminal



interface gigabitEthernet 0/0

ip address 10.10.10.65 255.255.255.192

no shutdown

exit



interface gigabitEthernet 0/1

ip address 10.10.11.2 255.255.255.252

no shutdown

exit



interface gigabitEthernet 0/2

ip address 10.10.11.5 255.255.255.252

no shutdown

exit



end

write memory





Router 3 (R3)

enable

configure terminal



interface gigabitEthernet 0/0

ip address 10.10.10.129 255.255.255.192

no shutdown

exit



interface gigabitEthernet 0/1

ip address 10.10.11.6 255.255.255.252

no shutdown

exit



end

write memory



Configure OSPF routing



**Wildcard mask = 255.255.255.255 − Subnet mask.**

We used OSPF process ID 1 and configured all networks in Area 0.

Router 1 (R1)

enable

configure terminal



router ospf 1

network 10.10.10.0 0.0.0.63 area 0

network 10.10.11.0 0.0.0.3 area 0



end

write memory





Router 2 (R2)

enable

configure terminal



router ospf 1

network 10.10.10.64 0.0.0.63 area 0

network 10.10.11.0 0.0.0.3 area 0

network 10.10.11.4 0.0.0.3 area 0



end

write memory





Router 3 (R3)

enable

configure terminal



router ospf 1

network 10.10.10.128 0.0.0.63 area 0

network 10.10.11.4 0.0.0.3 area 0



end

write memory



Command	Purpose

show ip interface brief	: Checks interface IP addresses and status

show ip route	: Displays the routing table

show ip protocols	: Displays configured routing protocols

show ip ospf neighbor	: Displays OSPF neighboring routers

show running-config	: Displays current router configuration

show ip ospf interface brief	: Displays OSPF-enabled interfaces

show startup-config	: Displays saved configuration





From PC1:

ping 10.10.10.66

ping 10.10.10.130





From PC2:

ping 10.10.10.2

ping 10.10.10.130





From PC3:

ping 10.10.10.2

ping 10.10.10.66



