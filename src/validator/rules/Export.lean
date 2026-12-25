import Library
/-! Prints the rows as `library.txt`: `lean --run Export.lean`. Each line is a list of fields with tabs between them. -/
open AuxidRules

def nameOf (m : Members) : List String := m.names.map (m.of ++ "::" ++ ·)

def twice (names : List String) : List String :=
  names.filter fun n => (names.filter (· == n)).length > 1

def listed (kind : Names) : List String :=
  ((classes ++ functions).filter (·.are == kind)).flatMap (·.names)

/-- What cannot be right about the rows, whatever the library does. -/
def wrong : List String :=
  (classes ++ functions).flatMap (fun g => (twice g.names).map (s!"{short g.are} lists {·} twice")) ++
  (twice ((classes ++ functions).map (short ·.are))).map (s!"there are two groups {·}") ++
  (twice (members.flatMap nameOf)).map (s!"two rows say what {·} does") ++
  (twice (algorithms.flatMap (·.names))).map (s!"two rows say what the algorithm {·} does") ++
  (members.filter fun m => m.of != "table" && !(listed .modelled).contains m.of).map (s!"{·.of} is not modelled") ++
  ((listed .table ++ listed .view).filter (!(listed .modelled).contains ·)).map (s!"{·} is not modelled") ++
  (members.filter fun m => m.looks && m.stores).map (s!"{·.of} has a row that changes nothing and stores something") ++
  ((listed .overView).filter (!(algorithms.flatMap (·.names)).contains ·)).map (s!"no row says what {·} takes")

def main : IO UInt32 := do
  if !wrong.isEmpty then
    for w in wrong do IO.eprintln w
    return 1
  IO.print "auxid-rules 1\n"
  for g in classes ++ functions do IO.print g.text
  for m in members do IO.print m.text
  for a in algorithms do IO.print a.text
  return 0
