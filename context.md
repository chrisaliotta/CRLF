
## Rules:
1. Absolutely nothing must block the main UI thread.
2. The application must load quickly and use as a little memory as possible.
3. The application is being built as a "bodyless" tool, meaning that it's primary purpose is to provide a frontend where all the backend business logic can be controlled outside of the application. This can be done through bash, python, or any other types of scripts that can be directly interfaced through either a command or IPC system.
4. The user should be able to provide their "own batteries" in terms of supplying the business logic for critical IDE functionalities; however, we will provide the starting logic (namely python scripts) should that the user is free to change or use.
5. The application should be built in a modular fashion with an orchestrator handling different processes. A dynamically linked library plugin approach will be implemented at some point in the future.

## Definition of "Bodyless"
The term comes from the concept of a "headless" systems. Headless systems are typically described as APIs that lack a frontend or user interface. Our application takes the opposite approach. We are creating a system where the focus is on creating a frontend that has all the abilities to support modern IDE functions, without the need to have these behaviors coded into the application. This allows the user to decide how they want autocomplete to behave, what LLM agent they wish to use, how code will be formatted, what scripts will be run, and how the application will look and feel.

