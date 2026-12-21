static int opt_top(int pick, int top, int n)
{
	if (n <= MC_OROWS)
		return 0;
	if (pick < top)
		top = pick;
	if (pick >= top + MC_OROWS)
		top = pick - MC_OROWS + 1;
	if (top > n - MC_OROWS)
		top = n - MC_OROWS;
	return top < 0 ? 0 : top;
}
