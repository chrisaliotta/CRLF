## Motivation
I really just wanted to create a lightweight text editor because Notepad sucks, Notepad++ kept getting hacked and was sloppy, and VSCode derivatives were too slow and memory hungry for quick work.

What happened was I realized that I could build a fully functional IDE with the same footprint as some of the more "lean" editors out there.

Most modern IDEs are all built using the Electron framework since it allows for cross operating system compatibility and easy development cross over from the web. Electron is a fucking beast in terms of the resouces needed to run. It is memory inefficeint because it is a wrapper around a browser and it is an unecessary abstraction that simply is not needed. With the advent of LLM coding agents and battle tested libraries like Qt, we should be able to build cross platform applications that require little memory overhead and use, while providing a responsive and pleasant experience for the user.

Secondly, most IDEs have too many features. Rather than try to build a tool that makes everyone happy, I have decided to build a tool where the user can shape it to their own needs without needing all the extra bells and whisltes that can contribute to platform bloat over time.

You want your tab-autocomplete to write the whole application with just a few words written? Great! You can write your own logic to do it. Hate seeing stupid configuration files for every javascript library you use freeloading in the root directory of your project? Awesome, tell the IDE to group these files into a virtual "configuration" folder (or hide them hidden from sight).

CRLF does exactly this. It is a C++ application written using the Qt library for cross platform capabilities. As such it uses a tiny fraction of what modern IDEs need in terms of memory and is smaller and faster than Notepad!
