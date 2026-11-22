1. why is the net when you add_input label set to the same label as the component itself?
2. the input_switches map:
  a. what is the point of it
  b. if the user adds a switch using public add method, it will not register in the map?
3. why is p\_inputs\_/p\_outputs\_ a vector of Components instead of Net s? are there components in this that are not Net s? it seems its always casted by as_net after accessing it

investigate as_net
