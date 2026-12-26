# Packages

One file for each library that `auxid add package` offers. Only libraries by IASoft are in here.

A commit goes into `[versions]` only after `auxid validate` found nothing in it, with these tools, as Strict, and its tests passed. Leave old versions in: projects that use them are checked against this list. The newest is first.

Several packages can come from one repository. Then each has the same `folder`, the same `[versions]`, and these keys:

- `parts_variable`: the CMake variable that says which parts to build. `parts` has this one and those that it needs, in that order
- `code`: the folder with the source of this part, for `auxid help`
- `replaced_by`, in the file of an older package: the names to use now. It stays on the list for the projects that have it
