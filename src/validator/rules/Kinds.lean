/-!
What the rows of the library model can say, and how they are written to `library.txt`. Nothing here is a row.
-/
namespace AuxidRules

/-- Lists of names of the standard library. What the validator does with each list is code. -/
inductive Names where
  -- Classes
  | modelled        -- The model knows every member function that Strict code may call.
  | table           -- The modelled maps and sets.
  | view            -- Borrows what it was made from.
  | ownsStream      -- A stream that owns its text or file, so Strict code can make one.
  | stream          -- Other streams.
  | defaultPolicy   -- What the library uses if nothing else is said. It holds no borrows.
  | hiddenRules     -- The type does not show the rules for using it, or it is a position in something else.
  | selfContained   -- Points to constants, or to memory that it owns.
  | onlyElements    -- Keeps nothing but its elements.
  | elementsInside  -- Its elements are in no other object, and are gone when it is.
  | keepsPromise    -- Moving from it does not make its elements empty.
  | emptyAfterMove  -- Moving from it leaves nothing in it.
  | checksElements  -- Outside the model, but hardened: it stops if there is no such element.
  | walkedByFor     -- A range-based for can go through it.
  | walkedByViews   -- std::views::reverse can go through it.
  | walkingPointer  -- The iterator of a library, followed in a range-based for like a pointer.
  | indexPosition   -- The iterator of a vector or a string.
  | nodePosition    -- The iterator of a map or a set.
  | forThreads      -- Made for several threads.
  | sendsElements   -- Can go to another thread if its elements can.
  -- Objects
  | standardOutput  -- Several threads can write to it at once.
  -- Functions
  | maths           -- Of C. Turns numbers into numbers, whatever they are.
  | harmlessBuiltin -- Of the compiler. Any numbers will do.
  | comparison
  | printing        -- Takes `Args &&`, and only reads them.
  | needsElement    -- Only defined for some positions, or if there is an element. Hardened: it stops otherwise.
  | needsValue      -- The same for std::optional.
  | hiddenRule      -- Outside the model, with a rule that its type does not show.
  | uncheckedElement -- Outside the model. Nothing is known to check that there is such an element.
  | looksUp         -- Outside the model. Changes nothing, even when it is not const.
  | convertsNothing -- Outside the model. Takes what it is given as it is.
  | writesStream | readsStream | streamState | ownStreamOnly | manipulator
  | overView        -- An algorithm of std::ranges that may look at a view.
  deriving Repr, DecidableEq

structure Group where
  are : Names
  names : List String

/-- What the result of a member function borrows. -/
inductive Gives where
  | nothing  -- A plain value.
  | self     -- The object, and it holds what the object holds.
  | contents -- What the object holds. For a view, that is what it views.
  deriving Repr, DecidableEq

/-- Member functions of a modelled class. One that is in no row is refused. -/
structure Members where
  of : String
  gives : Gives := .nothing
  looks : Bool := false  -- Changes nothing, even when it is not const.
  stores : Bool := false -- Keeps what the arguments hold.
  names : List String

/-- What an algorithm takes after the range. -/
inductive Takes where
  | nothing
  | value    -- Compares every element with this, or sets it.
  | callable -- Calls this with every element.
  deriving Repr, DecidableEq

structure Algorithms where
  takes : Takes
  writes : Bool := false
  sorts : Bool := false
  empties : Bool := false -- Leaves elements behind that were moved from.
  names : List String

/-! ## Writing them down -/

/-- `AuxidRules.Names.maths` as `maths`. -/
def short {α : Type} [Repr α] (a : α) : String :=
  ((toString (repr a)).splitOn ".").getLast!

def flag (name : String) (on : Bool) : List String := if on then [name] else []

def line (parts : List String) : String := "\t".intercalate parts ++ "\n"

def Group.text (g : Group) : String := line ("names" :: short g.are :: g.names)

def Members.text (m : Members) : String :=
  line ("members" :: m.of :: " ".intercalate (short m.gives :: flag "looks" m.looks ++ flag "stores" m.stores) :: m.names)

def Algorithms.text (a : Algorithms) : String :=
  line ("algorithms" :: " ".intercalate (short a.takes :: flag "writes" a.writes ++ flag "sorts" a.sorts ++
    flag "empties" a.empties) :: a.names)

end AuxidRules
