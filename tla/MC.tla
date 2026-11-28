------------------------------ MODULE MC ------------------------------
\* Конечные конфигурации TLC для ЛР № 3 (значения констант).
EXTENDS Paxos, TLC
CONSTANTS a1, a2, a3, p1, p2, v1, v2
mcAcceptors   == {a1, a2, a3}
mcProposers2  == {p1, p2}
mcProposers1  == {p1}
mcMyValue     == (p1 :> v1) @@ (p2 :> v2)
mcParity      == (p1 :> 1) @@ (p2 :> 0)
mcCrashedNone == {}
mcCrashedA3   == {a3}
mcCrashedTwo  == {a2, a3}
=======================================================================
