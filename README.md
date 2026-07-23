## About The Project
2D instances of the classic Conway's Game of Life are clichéd, 
so I decided to make a high-performance, real-time 3D version built 
using C++ and OpenGL.

It leverages OpenGL's compute shader support to calculate the cell states 
in parallel using the GPU. Additionally, the visualization is done using 
ray marching for improved performance.

This approach achieves 40+ FPS for grids of size 256^3, which is more than 
16 million cells.

![](images/3d_conway_demo1.png)
![](images/3d_conway_demo2.png)
![](images/3d_conway_demo4.png)

Additional info on my [website](https://chinalad.github.io/projects/3d_conway.html).

## Getting Started
Below are the steps in order to get the program running on your machine (hopefully):
1. Clone the repo
```sh
git clone https://github.com/ChinaLad/conway-3d.git
```
2. Make the project
```sh
mkdir build
cd build
cmake ..
make
```
4.  Run the program
```sh
./conway-3d
```

There is also a help menu reachable by running
```sh
./conway-3d -h
```

## Roadmap

- [ ] Improve the ability to pause and resume the simulation.
- [ ] Add memory usage statistics.
- [ ] Add movement hints.
- [ ] Add the ability to place and remove cells.
- [ ] Buy a faster GPU or further optimize the program.

I'm open to any suggestions.