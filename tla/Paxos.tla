------------------------------- MODULE Paxos -------------------------------
(***************************************************************************)
(* ЛР № 3. Однократный Paxos (Synod): 3 акцептора, 2 предлагающих.         *)
(* Сеть - множество msgs: сообщение может быть не доставлено (потеря),     *)
(* доставлено повторно (дублирование) и в любом порядке (переупорядочение).*)
(* Акцепторы из Crashed не делают шагов (crash-stop).                     *)
(* Mutation - множество ошибочных модификаций (пусто = корректная модель).*)
(***************************************************************************)
EXTENDS Integers, FiniteSets

CONSTANTS Acceptors,   \* {a1, a2, a3}
          Proposers,   \* {p1, p2}
          MyValue,     \* [p \in Proposers |-> собственное значение]
          MaxBallot,   \* номера попыток 1..MaxBallot
          Crashed,     \* отказавшие акцепторы, |Crashed| <= 1
          Mutation,    \* подмножество {"shared_ballot", "ignore_votes", "prepare_ge"}
          Parity,      \* [p |-> 0 или 1]: p1 - нечетные номера, p2 - четные
          None         \* "нет принятого значения" (модельное значение)

Ballots == 1..MaxBallot
Values  == {MyValue[p] : p \in Proposers}
Quorums == {Q \in SUBSET Acceptors : 2 * Cardinality(Q) > Cardinality(Acceptors)}
Alive   == Acceptors \ Crashed

\* R1: номера попыток разных предлагающих различны (p1 - нечетные, p2 - четные).
\* Мутация shared_ballot (S11 из ЛР № 2) снимает это допущение.
CanUse(p, b) ==
  IF "shared_ballot" \in Mutation THEN TRUE
  ELSE b % 2 = Parity[p]

VARIABLES maxBal,   \* maxBal[a]  - наибольший обещанный номер (Acceptor::maxBal_)
          maxVBal,  \* maxVBal[a] - номер последнего принятого (acc_->ballot), 0 = нет
          maxVal,   \* maxVal[a]  - последнее принятое значение (acc_->value)
          msgs      \* отправленные сообщения

vars == <<maxBal, maxVBal, maxVal, msgs>>

Message ==
       [type : {"1a"}, bal : Ballots, from : Proposers]
  \cup [type : {"1b"}, bal : Ballots, acc : Acceptors, to : Proposers, mbal : Ballots \cup {0},
        mval : Values \cup {None}]
  \cup [type : {"2a"}, bal : Ballots, val : Values, from : Proposers]
  \cup [type : {"2b"}, bal : Ballots, val : Values, acc : Acceptors]

TypeOK == /\ maxBal  \in [Acceptors -> Ballots \cup {0}]
          /\ maxVBal \in [Acceptors -> Ballots \cup {0}]
          /\ maxVal  \in [Acceptors -> Values \cup {None}]
          /\ msgs \subseteq Message

Init == /\ maxBal  = [a \in Acceptors |-> 0]
        /\ maxVBal = [a \in Acceptors |-> 0]
        /\ maxVal  = [a \in Acceptors |-> None]
        /\ msgs = {}

Send(m) == msgs' = msgs \cup {m}

\* R1: Prepare(b)
Phase1a(p, b) ==
  /\ CanUse(p, b)
  /\ ~\E m \in msgs : m.type = "1a" /\ m.bal = b /\ m.from = p
  /\ Send([type |-> "1a", bal |-> b, from |-> p])
  /\ UNCHANGED <<maxBal, maxVBal, maxVal>>

\* R2: Promise только при b > maxBal[a]  (Acceptor::onPrepare)
PromiseOK(a, b) == IF "prepare_ge" \in Mutation THEN b >= maxBal[a] ELSE b > maxBal[a]

Phase1b(a) ==
  /\ a \in Alive
  /\ \E m \in msgs :
       /\ m.type = "1a"
       /\ PromiseOK(a, m.bal)
       /\ maxBal' = [maxBal EXCEPT ![a] = m.bal]
       /\ Send([type |-> "1b", bal |-> m.bal, acc |-> a, to |-> m.from,  \* ответ отправителю
                mbal |-> maxVBal[a], mval |-> maxVal[a]])
  /\ UNCHANGED <<maxVBal, maxVal>>

\* R3: после кворума Promise - значение с наибольшим номером, иначе собственное
Phase2a(p, b) ==
  /\ CanUse(p, b)
  /\ ~\E m \in msgs : m.type = "2a" /\ m.bal = b /\ m.from = p
  /\ \E Q \in Quorums :
       LET Q1b  == {m \in msgs : m.type = "1b" /\ m.acc \in Q /\ m.bal = b /\ m.to = p}
           Q1bv == {m \in Q1b : m.mbal > 0}
       IN /\ \A a \in Q : \E m \in Q1b : m.acc = a
          /\ \E v \in Values :
               /\ IF Q1bv = {} \/ "ignore_votes" \in Mutation
                    THEN v = MyValue[p]
                    ELSE \E m \in Q1bv : /\ m.mval = v
                                          /\ \A mm \in Q1bv : m.mbal >= mm.mbal
               /\ Send([type |-> "2a", bal |-> b, val |-> v, from |-> p])
  /\ UNCHANGED <<maxBal, maxVBal, maxVal>>

\* R4: Accept при b >= maxBal[a]  (Acceptor::onAccept)
Phase2b(a) ==
  /\ a \in Alive
  /\ \E m \in msgs :
       /\ m.type = "2a"
       /\ m.bal >= maxBal[a]
       /\ maxBal'  = [maxBal  EXCEPT ![a] = m.bal]
       /\ maxVBal' = [maxVBal EXCEPT ![a] = m.bal]
       /\ maxVal'  = [maxVal  EXCEPT ![a] = m.val]
       /\ Send([type |-> "2b", bal |-> m.bal, val |-> m.val, acc |-> a])

Next == \/ \E p \in Proposers, b \in Ballots : Phase1a(p, b) \/ Phase2a(p, b)
        \/ \E a \in Acceptors : Phase1b(a) \/ Phase2b(a)

Spec == Init /\ [][Next]_vars

\* Для свойства живости: справедливость только для живых акцепторов
\* и предлагающих (потеря сообщений навсегда исключается условием WF).
FairSpec == Spec
  /\ \A p \in Proposers, b \in Ballots : WF_vars(Phase1a(p, b)) /\ WF_vars(Phase2a(p, b))
  /\ \A a \in Alive : WF_vars(Phase1b(a)) /\ WF_vars(Phase2b(a))

-----------------------------------------------------------------------------
\* R5: значение выбрано, если его принял кворум с одним номером
VotedFor(a, b, v) == \E m \in msgs : m.type = "2b" /\ m.acc = a /\ m.bal = b /\ m.val = v
chosen == {v \in Values : \E b \in Ballots, Q \in Quorums : \A a \in Q : VotedFor(a, b, v)}

\* P1: все принятые акцептором номера не превосходят maxBal[a]
P1_AcceptedLeMaxBal ==
  /\ \A m \in msgs : m.type = "2b" => m.bal <= maxBal[m.acc]
  /\ \A a \in Acceptors : maxVBal[a] <= maxBal[a]
\* P2: для каждого номера не более одного значения в Accept(n, v)
P2_OneValuePerBallot ==
  \A m1, m2 \in msgs : (m1.type = "2a" /\ m2.type = "2a" /\ m1.bal = m2.bal) => m1.val = m2.val
\* P3: Agreement
P3_Agreement == Cardinality(chosen) <= 1
\* P4: Validity
Proposed == {MyValue[m.from] : m \in {mm \in msgs : mm.type = "1a"}}
P4_Validity == chosen \subseteq Proposed
\* P5: условный прогресс
P5_Progress == <>(chosen # {})
=============================================================================
